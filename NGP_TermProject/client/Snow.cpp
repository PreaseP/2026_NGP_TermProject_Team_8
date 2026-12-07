#include "Snow.h"
#include "Map.h"
#include "stb_image.h"
#include <iostream>
#include <algorithm>

Snow::Snow(const std::string& texturePath) : texturePath(texturePath)
{
}

Snow::~Snow()
{
    cleanup();
}

// [OnExit 6] Shared by OnExit and the destructor; reset IDs to prevent double deletion.
void Snow::cleanup()
{
    if (vao != 0) {
        glDeleteVertexArrays(1, &vao);
        glDeleteBuffers(1, &vbo);
        glDeleteBuffers(1, &nbo);
        glDeleteBuffers(1, &tbo);
        if (alphaVBO != 0) glDeleteBuffers(1, &alphaVBO);
    }

    if (textureLoaded && textureID != 0) {
        glDeleteTextures(1, &textureID);
    }
    vao = vbo = nbo = tbo = alphaVBO = textureID = 0;
    textureLoaded = false;
    totalVertexCount = 0;
    wallVisuals.clear();
    needsUpdate = true;
}

void Snow::loadTexture() const
{
    if (textureLoaded) return;

    glGenTextures(1, &textureID);
    glBindTexture(GL_TEXTURE_2D, textureID);

    // 텍스처 파라미터 설정
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    int width, height, channels;
    stbi_set_flip_vertically_on_load(true);
    unsigned char* data = stbi_load(texturePath.c_str(), &width, &height, &channels, 0);

    if (data) {
        GLenum format;
        if (channels == 1)
            format = GL_RED;
        else if (channels == 3)
            format = GL_RGB;
        else if (channels == 4)
            format = GL_RGBA;
        else
            format = GL_RGB;

        glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, format, GL_UNSIGNED_BYTE, data);
        glGenerateMipmap(GL_TEXTURE_2D);

        std::cout << "눈 텍스처 로드 성공: " << texturePath << " (" << width << "x" << height << ", " << channels << " channels)" << std::endl;
        textureLoaded = true;
    }
    else {
        std::cerr << "눈 텍스처 로드 실패: " << texturePath << std::endl;
        unsigned char whitePixel[3] = { 255, 255, 255 };
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 1, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, whitePixel);
        textureLoaded = true;
    }

    stbi_image_free(data);
    glBindTexture(GL_TEXTURE_2D, 0);
}

// [11.26] 그릴 눈 벽의 위치나 높이가 바뀔 때만 모양을 다시 만든다.
void Snow::setWallVisuals(std::vector<SnowWallVisual> walls)
{
    if (wallVisuals == walls) return;

    wallVisuals.swap(walls);
    needsUpdate = true;
}

void Snow::updateBuffers() const
{
    if (vao == 0) {
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glGenBuffers(1, &nbo);
        glGenBuffers(1, &tbo);
        glGenBuffers(1, &alphaVBO);
    }

    std::vector<glm::vec3> allVertices, allNormals;
    std::vector<glm::vec2> allTexCoords;
    std::vector<float> allAlphas;
    std::vector<glm::vec3> outline;

    auto addOutline = [&outline](const glm::vec3& center, float height) {
        const glm::vec3 half = glm::vec3(BLOCK_SIZE, height, BLOCK_SIZE) * 0.5f + glm::vec3(0.004f);
        for (int axis = 0; axis < 3; ++axis) {
            for (int corner = 0; corner < 4; ++corner) {
                glm::vec3 offset = -half;
                const int first = (axis + 1) % 3;
                const int second = (axis + 2) % 3;
                if (corner & 1) offset[first] = half[first];
                if (corner & 2) offset[second] = half[second];
                outline.push_back(center + offset);
                offset[axis] = half[axis];
                outline.push_back(center + offset);
            }
        }
    };

    // [11.26] 경기에서 받은 중심과 표시 높이로 기존 눈 블록을 만든다.
    for (const SnowWallVisual& wall : wallVisuals) {
        generateSnowBlock(wall.center.x, wall.center.y, wall.center.z,
            BLOCK_SIZE, wall.height, BLOCK_SIZE,
            allVertices, allNormals, allTexCoords, allAlphas, 1.0f);
        addOutline(wall.center, wall.height);
    }

    totalVertexCount = static_cast<GLsizei>(allVertices.size());
    outlineVertexCount = static_cast<GLsizei>(outline.size());
    allVertices.insert(allVertices.end(), outline.begin(), outline.end());
    allNormals.resize(allVertices.size(), glm::vec3(0.0f, 1.0f, 0.0f));
    allTexCoords.resize(allVertices.size(), glm::vec2(0.0f));
    allAlphas.resize(allVertices.size(), 1.0f);

    if (totalVertexCount > 0) {
        glBindVertexArray(vao);

        // 버텍스 위치 데이터
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, allVertices.size() * sizeof(glm::vec3),
            allVertices.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);

        // 법선 데이터
        glBindBuffer(GL_ARRAY_BUFFER, nbo);
        glBufferData(GL_ARRAY_BUFFER, allNormals.size() * sizeof(glm::vec3),
            allNormals.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);

        // 텍스처 좌표 데이터
        glBindBuffer(GL_ARRAY_BUFFER, tbo);
        glBufferData(GL_ARRAY_BUFFER, allTexCoords.size() * sizeof(glm::vec2),
            allTexCoords.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(glm::vec2), (void*)0);

        // 알파 값 데이터
        glBindBuffer(GL_ARRAY_BUFFER, alphaVBO);
        glBufferData(GL_ARRAY_BUFFER, allAlphas.size() * sizeof(float),
            allAlphas.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(float), (void*)0);

        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }
}

void Snow::generateSnowBlock(float x, float y, float z, float width, float height, float depth,
    std::vector<glm::vec3>& vertices, std::vector<glm::vec3>& normals,
    std::vector<glm::vec2>& texCoords, std::vector<float>& alphas,
    float alpha) const
{
    float halfWidth = width / 2.0f;
    float halfHeight = height / 2.0f;
    float halfDepth = depth / 2.0f;

    glm::vec3 v[8] = {
        {x - halfWidth, y - halfHeight, z - halfDepth},
        {x + halfWidth, y - halfHeight, z - halfDepth},
        {x + halfWidth, y + halfHeight, z - halfDepth},
        {x - halfWidth, y + halfHeight, z - halfDepth},
        {x - halfWidth, y - halfHeight, z + halfDepth},
        {x + halfWidth, y - halfHeight, z + halfDepth},
        {x + halfWidth, y + halfHeight, z + halfDepth},
        {x - halfWidth, y + halfHeight, z + halfDepth}
    };

    int faces[6][6] = {
        {0, 3, 2, 2, 1, 0}, // 전면
        {4, 5, 6, 6, 7, 4}, // 후면
        {0, 4, 7, 7, 3, 0}, // 좌측면
        {1, 2, 6, 6, 5, 1}, // 우측면
        {3, 7, 6, 6, 2, 3}, // 윗면
        {0, 1, 5, 5, 4, 0}  // 아랫면
    };

    glm::vec3 faceNormals[6] = {
        {0, 0, -1}, {0, 0, 1}, {-1, 0, 0},
        {1, 0, 0}, {0, 1, 0}, {0, -1, 0}
    };

    float heightRatio = std::min(height / 3.0f, 1.0f);
    float sideTexTop = heightRatio;

    for (int face = 0; face < 6; ++face) {
        for (int vertex = 0; vertex < 6; ++vertex) {
            vertices.push_back(v[faces[face][vertex]]);
            normals.push_back(faceNormals[face]);
            alphas.push_back(alpha);

            glm::vec2 texCoord;
            if (face == 4 || face == 5) { // 윗면/아랫면
                switch (vertex % 4) {
                case 0: texCoord = { 0.0f, 0.0f }; break;
                case 1: texCoord = { 1.0f, 0.0f }; break;
                case 2: texCoord = { 1.0f, 1.0f }; break;
                case 3: texCoord = { 0.0f, 1.0f }; break;
                }
            }
            else { // 측면
                switch (vertex % 4) {
                case 0: texCoord = { 0.0f, 0.0f }; break;
                case 1: texCoord = { 1.0f, 0.0f }; break;
                case 2: texCoord = { 1.0f, sideTexTop }; break;
                case 3: texCoord = { 0.0f, sideTexTop }; break;
                }
            }
            texCoords.push_back(texCoord);
        }
    }
}

void Snow::render(GLuint shaderProgram) const
{
    if (wallVisuals.empty()) return;

    if (needsUpdate) {
        updateBuffers();
        needsUpdate = false;
    }

    if (!textureLoaded) {
        loadTexture();
    }

    if (totalVertexCount > 0) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        if (textureLoaded && textureID != 0) {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, textureID);
        }


        GLint modelLoc = glGetUniformLocation(shaderProgram, "model");
        GLint useTextureLoc = glGetUniformLocation(shaderProgram, "useTexture");
        GLint vColorLoc = glGetUniformLocation(shaderProgram, "vColor");

        glm::mat4 model = glm::mat4(1.0f);
        if (modelLoc != -1) glUniformMatrix4fv(modelLoc, 1, GL_FALSE, &model[0][0]);
        if (useTextureLoc != -1) glUniform1i(useTextureLoc, textureLoaded ? 1 : 0);
        if (vColorLoc != -1) glUniform3f(vColorLoc, 1.0f, 1.0f, 1.0f);

        glBindVertexArray(vao);
        glDrawArrays(GL_TRIANGLES, 0, totalVertexCount);

        const GLint lightingLoc = glGetUniformLocation(shaderProgram, "lightingEnabled");
        if (useTextureLoc != -1) glUniform1i(useTextureLoc, 0);
        if (lightingLoc != -1) glUniform1i(lightingLoc, 0);
        if (vColorLoc != -1) glUniform3f(vColorLoc, 0.35f, 0.42f, 0.52f);
        glLineWidth(2.0f);
        glDrawArrays(GL_LINES, totalVertexCount, outlineVertexCount);
        glLineWidth(1.0f);
        if (lightingLoc != -1) glUniform1i(lightingLoc, 1);
        if (useTextureLoc != -1) glUniform1i(useTextureLoc, textureLoaded ? 1 : 0);
        if (vColorLoc != -1) glUniform3f(vColorLoc, 1.0f, 1.0f, 1.0f);
        glBindVertexArray(0);

        glDisable(GL_BLEND);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
}

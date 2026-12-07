#include "Snowball.h"
#include <cmath>

Snowball::Snowball(float radius)
    : vao(0), vbo(0), nbo(0), tbo(0), vertexCount(0)
{
    initializeBuffers(radius);
}

Snowball::~Snowball()
{
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vbo);
    glDeleteBuffers(1, &nbo);
    glDeleteBuffers(1, &tbo);
}

void Snowball::generateSphere(float radius, int segments, std::vector<glm::vec3>& vertices, 
                             std::vector<glm::vec3>& normals, std::vector<glm::vec2>& texCoords)
{
    vertices.clear();
    normals.clear();
    texCoords.clear();

    const float PI = 3.14159265359f;

    for (int i = 0; i <= segments; ++i) {
        float lat = static_cast<float>(i) / segments * PI - PI / 2.0f;
        float cosLat = cos(lat);
        float sinLat = sin(lat);

        for (int j = 0; j <= segments; ++j) {
            float lon = static_cast<float>(j) / segments * 2.0f * PI;
            float cosLon = cos(lon);
            float sinLon = sin(lon);

            glm::vec3 vertex(radius * cosLat * cosLon, radius * sinLat, radius * cosLat * sinLon);
            glm::vec3 normal = glm::normalize(vertex);
            glm::vec2 texCoord(static_cast<float>(j) / segments, static_cast<float>(i) / segments);

            vertices.push_back(vertex);
            normals.push_back(normal);
            texCoords.push_back(texCoord);
        }
    }

    std::vector<glm::vec3> finalVertices, finalNormals;
    std::vector<glm::vec2> finalTexCoords;

    for (int i = 0; i < segments; ++i) {
        for (int j = 0; j < segments; ++j) {
            int current = i * (segments + 1) + j;
            int next = current + segments + 1;

            // 첫 번째 삼각형
            finalVertices.push_back(vertices[current]);
            finalVertices.push_back(vertices[next]);
            finalVertices.push_back(vertices[current + 1]);
            
            finalNormals.push_back(normals[current]);
            finalNormals.push_back(normals[next]);
            finalNormals.push_back(normals[current + 1]);
            
            finalTexCoords.push_back(texCoords[current]);
            finalTexCoords.push_back(texCoords[next]);
            finalTexCoords.push_back(texCoords[current + 1]);

            // 두 번째 삼각형
            finalVertices.push_back(vertices[next]);
            finalVertices.push_back(vertices[next + 1]);
            finalVertices.push_back(vertices[current + 1]);
            
            finalNormals.push_back(normals[next]);
            finalNormals.push_back(normals[next + 1]);
            finalNormals.push_back(normals[current + 1]);
            
            finalTexCoords.push_back(texCoords[next]);
            finalTexCoords.push_back(texCoords[next + 1]);
            finalTexCoords.push_back(texCoords[current + 1]);
        }
    }

    vertices = finalVertices;
    normals = finalNormals;
    texCoords = finalTexCoords;
}

void Snowball::initializeBuffers(float radius)
{
    std::vector<glm::vec3> vertices, normals;
    std::vector<glm::vec2> texCoords;
    
    generateSphere(radius, 16, vertices, normals, texCoords);
    vertexCount = static_cast<GLsizei>(vertices.size());

    // OpenGL 버퍼 생성
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glGenBuffers(1, &nbo);
    glGenBuffers(1, &tbo);

    glBindVertexArray(vao);

    // 버텍스 위치 데이터
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(glm::vec3), vertices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);

    // 법선 데이터
    glBindBuffer(GL_ARRAY_BUFFER, nbo);
    glBufferData(GL_ARRAY_BUFFER, normals.size() * sizeof(glm::vec3), normals.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);

    // 텍스처 좌표 데이터
    glBindBuffer(GL_ARRAY_BUFFER, tbo);
    glBufferData(GL_ARRAY_BUFFER, texCoords.size() * sizeof(glm::vec2), texCoords.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(glm::vec2), (void*)0);

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Snowball::render(GLuint shaderProgram, const glm::vec3& color, GLuint texture) const
{
    // 모델 행렬
    glm::mat4 model = glm::translate(glm::mat4(1.0f), position);
    
    // 법선 행렬
    glm::mat3 normalMatrix = glm::mat3(glm::transpose(glm::inverse(model)));
    
    GLint modelLoc = glGetUniformLocation(shaderProgram, "model");
    GLint normalMatrixLoc = glGetUniformLocation(shaderProgram, "normalMatrix");
    GLint vColorLoc = glGetUniformLocation(shaderProgram, "vColor");
    GLint useTextureLoc = glGetUniformLocation(shaderProgram, "useTexture");
    
    if (modelLoc != -1) {
        glUniformMatrix4fv(modelLoc, 1, GL_FALSE, &model[0][0]);
    }
    if (normalMatrixLoc != -1) {
        glUniformMatrix3fv(normalMatrixLoc, 1, GL_FALSE, &normalMatrix[0][0]);
    }
    if (vColorLoc != -1) {
        glUniform3f(vColorLoc, color.r, color.g, color.b);
    }
    if (useTextureLoc != -1) {
        glUniform1i(useTextureLoc, texture != 0);
    }
    if (texture != 0) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texture);
    }

    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, vertexCount);
    glBindVertexArray(0);
    if (texture != 0) glBindTexture(GL_TEXTURE_2D, 0);
}

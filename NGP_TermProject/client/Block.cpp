#include "Block.h"
#include <vector>
#include <gl/glm/glm.hpp>
#include <gl/glm/ext.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <unordered_map>

#include "stb_image.h"

namespace {
    std::unordered_map<std::string, GLuint> sharedTextures;

    struct UniformLocations {
        GLuint program = 0;
        GLint model = -1;
        GLint color = -1;
        GLint useTexture = -1;
        GLint texture = -1;
    };

    UniformLocations uniforms;
}

Block::Block() : x(0.0f), y(0.0f), z(0.0f), size(10.0f), texturePath("oak_planks.png")
{
    
}

Block::Block(float x, float y, float z, float size, const std::string& texturePath) 
    : x(x), y(y), z(z), size(size), texturePath(texturePath)
{
    
}

Block::Block(const Block& other) 
    : x(other.x), y(other.y), z(other.z), size(other.size), texturePath(other.texturePath)
{
 
}

Block& Block::operator=(const Block& other)
{
    if (this != &other) {
        if (isInitialized) {
            glDeleteVertexArrays(1, &vao);
            glDeleteBuffers(1, &vbo);
            glDeleteBuffers(1, &nbo);
            glDeleteBuffers(1, &tbo);
            isInitialized = false;
            vao = vbo = nbo = tbo = 0;
            count = 0;
        }
        texture = 0;
        
        x = other.x;
        y = other.y;
        z = other.z;
        size = other.size;
        texturePath = other.texturePath;
    }
    return *this;
}

Block::~Block()
{
    if (isInitialized) {
        glDeleteVertexArrays(1, &vao);
        glDeleteBuffers(1, &vbo);
        glDeleteBuffers(1, &nbo);
        glDeleteBuffers(1, &tbo);
    }
}

void Block::setPosition(float x, float y, float z)
{
    this->x = x;
    this->y = y;
    this->z = z;
}

void Block::setSize(float size)
{
    this->size = size;
    if (isInitialized) {
        initialize();
    }
}

void Block::setTexture(const std::string& texturePath)
{
    this->texturePath = texturePath;
    texture = 0;
}

void Block::ReleaseSharedResources()
{
    for (const auto& entry : sharedTextures)
        glDeleteTextures(1, &entry.second);
    sharedTextures.clear();
    uniforms = {};
}

void Block::loadTexture() const
{
    if (texture != 0) return;

    const auto cached = sharedTextures.find(texturePath);
    if (cached != sharedTextures.end()) {
        texture = cached->second;
        return;
    }

    glGenTextures(1, &texture);
    if (texture == 0) return;
    glBindTexture(GL_TEXTURE_2D, texture);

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
        
        std::cout << "텍스처 로드 성공: " << texturePath << " (" << width << "x" << height << ", " << channels << " channels)" << std::endl;
    }
    else {
        std::cerr << "텍스처 로드 실패: " << texturePath << std::endl;
        unsigned char whitePixel[3] = {255, 255, 255};
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 1, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, whitePixel);
    }
    
    stbi_image_free(data);
    glBindTexture(GL_TEXTURE_2D, 0);
    sharedTextures.emplace(texturePath, texture);
}

void Block::initialize() const
{
    if (isInitialized) {
        glDeleteVertexArrays(1, &vao);
        glDeleteBuffers(1, &vbo);
        glDeleteBuffers(1, &nbo);
        glDeleteBuffers(1, &tbo);
    }

    float half = size / 2.0f;
    std::vector<glm::vec3> vertices = {
        // 앞면
        {-half, -half, +half}, {+half, -half, +half}, {+half, +half, +half},
        {+half, +half, +half}, {-half, +half, +half}, {-half, -half, +half},
        
        // 뒷면
        {+half, -half, -half}, {-half, -half, -half}, {-half, +half, -half},
        {-half, +half, -half}, {+half, +half, -half}, {+half, -half, -half},
        
        // 왼쪽 면
        {-half, -half, -half}, {-half, -half, +half}, {-half, +half, +half},
        {-half, +half, +half}, {-half, +half, -half}, {-half, -half, -half},
        
        // 오른쪽 면
        {+half, -half, +half}, {+half, -half, -half}, {+half, +half, -half},
        {+half, +half, -half}, {+half, +half, +half}, {+half, -half, +half},
        
        // 윗면
        {-half, +half, +half}, {+half, +half, +half}, {+half, +half, -half},
        {+half, +half, -half}, {-half, +half, -half}, {-half, +half, +half},
        
        // 아랫면
        {-half, -half, -half}, {+half, -half, -half}, {+half, -half, +half},
        {+half, -half, +half}, {-half, -half, +half}, {-half, -half, -half}
    };

    std::vector<glm::vec3> normals = {
        {0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1},
        {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1},
        {-1, 0, 0}, {-1, 0, 0}, {-1, 0, 0}, {-1, 0, 0}, {-1, 0, 0}, {-1, 0, 0},
        {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0},
        {0, 1, 0}, {0, 1, 0}, {0, 1, 0}, {0, 1, 0}, {0, 1, 0}, {0, 1, 0},
        {0, -1, 0}, {0, -1, 0}, {0, -1, 0}, {0, -1, 0}, {0, -1, 0}, {0, -1, 0}
    };

    // 텍스처 좌표
    std::vector<glm::vec2> texCoords = {
        // 앞면
        {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f},
        {1.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 0.0f},
        
        // 뒷면
        {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f},
        {1.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 0.0f},
        
        // 왼쪽 면
        {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f},
        {1.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 0.0f},
        
        // 오른쪽 면
        {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f},
        {1.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 0.0f},
        
        // 윗면
        {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f},
        {1.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 0.0f},
        
        // 아랫면
        {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f},
        {1.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 0.0f}
    };

    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glGenBuffers(1, &nbo);
    glGenBuffers(1, &tbo);

    glBindVertexArray(vao);

    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(glm::vec3), vertices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);

    glBindBuffer(GL_ARRAY_BUFFER, nbo);
    glBufferData(GL_ARRAY_BUFFER, normals.size() * sizeof(glm::vec3), normals.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);

    glBindBuffer(GL_ARRAY_BUFFER, tbo);
    glBufferData(GL_ARRAY_BUFFER, texCoords.size() * sizeof(glm::vec2), texCoords.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(glm::vec2), (void*)0);

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    count = static_cast<GLsizei>(vertices.size());
    isInitialized = true;
    
    loadTexture();
}

void Block::render(GLuint shaderProgram, const glm::vec3& color) const
{
    if (!isInitialized)
        initialize();
    else if (texture == 0)
        loadTexture();

    if (texture != 0) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texture);
    }

    glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(x, y, z));
    
    if (uniforms.program != shaderProgram) {
        uniforms = {
            shaderProgram,
            glGetUniformLocation(shaderProgram, "model"),
            glGetUniformLocation(shaderProgram, "vColor"),
            glGetUniformLocation(shaderProgram, "useTexture"),
            glGetUniformLocation(shaderProgram, "texture1")
        };
    }

    if (uniforms.model != -1) {
        glUniformMatrix4fv(uniforms.model, 1, GL_FALSE, &model[0][0]);
    }
    if (uniforms.color != -1) {
        glUniform3f(uniforms.color, color.r, color.g, color.b);
    }
    if (uniforms.useTexture != -1) {
        glUniform1i(uniforms.useTexture, texture != 0 ? 1 : 0);
    }
    if (uniforms.texture != -1) {
        glUniform1i(uniforms.texture, 0);
    }

    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, count);
    glBindVertexArray(0);
    
    glBindTexture(GL_TEXTURE_2D, 0);
}

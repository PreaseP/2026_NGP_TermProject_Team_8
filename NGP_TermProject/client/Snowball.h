#pragma once
#include <gl/glew.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/ext.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>
#include <vector>

class Snowball
{
private:
    GLuint vao, vbo, nbo, tbo;
    GLsizei vertexCount;
    glm::vec3 position{ 0.0f };

    void generateSphere(float radius, int segments, std::vector<glm::vec3>& vertices,
        std::vector<glm::vec3>& normals, std::vector<glm::vec2>& texCoords);

    void initializeBuffers(float radius);

public:
    explicit Snowball(float radius);
    ~Snowball();

    Snowball(const Snowball&) = delete;
    Snowball& operator=(const Snowball&) = delete;

    void render(GLuint shaderProgram, const glm::vec3& color = glm::vec3(1.0f, 1.0f, 1.0f),
        GLuint texture = 0) const;

    // [11.23] 화면에 그릴 위치를 지정한다.
    void setPosition(const glm::vec3& pos) { position = pos; }
};

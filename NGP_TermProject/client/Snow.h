#pragma once
#include <gl/glew.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/ext.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>
#include <vector>
#include <string>

struct SnowWallVisual {
    glm::vec3 center;
    float height;

    bool operator==(const SnowWallVisual& other) const {
        return center == other.center && height == other.height;
    }
};

class Snow
{
private:
    std::vector<SnowWallVisual> wallVisuals;

    mutable GLuint vao = 0;
    mutable GLuint vbo = 0;
    mutable GLuint nbo = 0;
    mutable GLuint tbo = 0;
    mutable GLuint alphaVBO = 0;
    mutable GLsizei totalVertexCount = 0;
    mutable GLsizei outlineVertexCount = 0;
    mutable bool needsUpdate = true;

    mutable GLuint textureID = 0;
    mutable bool textureLoaded = false;
    std::string texturePath;

    void updateBuffers() const;
    void generateSnowBlock(float x, float y, float z, float width, float height, float depth,
        std::vector<glm::vec3>& vertices, std::vector<glm::vec3>& normals,
        std::vector<glm::vec2>& texCoords, std::vector<float>& alphas,
        float alpha) const;

    void loadTexture() const;

public:
    Snow(const std::string& texturePath = "snow.png");
    ~Snow();

    // [OnExit 6] Release GL resources before the window is destroyed. Safe to repeat.
    void cleanup();

    void setWallVisuals(std::vector<SnowWallVisual> walls);

    void render(GLuint shaderProgram) const;
};

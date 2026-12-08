#pragma once
#include <gl/glew.h>
#include <gl/glm/glm.hpp>
#include <string>

struct RoomSummary;
struct RoomPlayerInfo;

class TitleScreen {
public:
    TitleScreen();
    ~TitleScreen();

    void initialize();
    void render(GLuint shaderProgram) const;
    void renderLobby(GLuint shaderProgram, const RoomSummary* rooms, int roomCount,
        int selectedRoomIndex, const std::string& error) const;
    void renderRoomEntry(GLuint shaderProgram, int roomId, int slot,
        const RoomPlayerInfo* players) const;
    void cleanup();
    void renderLoginUI(GLuint shaderProgram, const char* name, const std::string& error,
        const char* serverAddress, bool serverFocused, bool serverSelected) const;
    bool IsMouseOverLoginInput(int x, int y, int width, int height, bool server) const;
    bool hitsStart(int x, int y, int width, int height) const;
    void SetMousePosition(int x, int y);
    bool IsMouseOverBackButton(int x, int y, int width, int height) const;
    bool IsMouseOverCharacterArrow(int x, int y, int width, int height, bool left) const;
    void ChangeCharacterPreview(int direction, int serverCharacter);
    void ResetCharacterPreview();
    int GetPreviewCharacter(int serverCharacter) const;
    bool IsMouseOverCharacterConfirm(int x, int y, int width, int height) const;
    bool IsMouseOverGameStartButton(int x, int y, int width, int height) const;
    void centeredText(GLuint shader, const std::string& text, float y, float r, float g, float b,
        float size = 18.0f, float centerX = 600.0f) const;
    void PlayNameError();

private:
    void initializeBuffers();
    void loadTitleTexture();
    void loadStartTexture();
    void loadLobbyTexture(const char* path, GLuint& textureId);
    void loadFontTexture();
    void drawUIQuad(GLuint shader, float x, float y, float w, float h,
        GLuint texture, const glm::vec4& color, const glm::vec4& uv = glm::vec4(0, 0, 1, 1)) const;
    void panel(GLuint shader, float x, float y, float w, float h, float r, float g, float b, float a) const;
    GLuint fontTextureId = 0;
    float startScale() const;
    float startErrorStrength() const;
    float startOffsetX() const;
    const int START_ERROR_MS = 450;
    int startErrorTime = -1;
    int startPausedTime = 0;
    GLuint startTextureId = 0;
    float startUV[4] = {0, 0, 1, 1};
    float startAspect = 5.5f;

    GLuint vao;
    GLuint vbo;
    bool isInitialized;

    GLuint titleTextureId = 0;
    GLuint lobbyBackgroundTextureId = 0;
    GLuint lobbyRoomButtonTextureId = 0;
    GLuint lobbyRoomSelectedTextureId = 0;
    GLuint lobbyTextTextureId = 0;
    GLuint roomBackTextureId = 0;
    GLuint roomBackHoverTextureId = 0;
    GLuint roomTitleTextureId = 0;
    GLuint roomNumberTextureIds[3] = {};
    GLuint roomPlayerFrameTextureId = 0;
    GLuint roomOpponentFrameTextureId = 0;
    GLuint roomPlayerLabelTextureId = 0;
    GLuint roomOpponentLabelTextureId = 0;
    GLuint roomCharacterSteveTextureId = 0;
    GLuint roomCharacterAlexTextureId = 0;
    GLuint roomCharacterUnknownTextureId = 0;

    GLuint roomCharacterArrowTextureIds[2] = {};
    GLuint roomCharacterArrowHoverTextureIds[2] = {};
    GLuint roomCharacterConfirmTextureId = 0;
    GLuint roomCharacterConfirmHoverTextureId = 0;
    const float CHARACTER_CONFIRM_X = 320.0f;
    const float CHARACTER_CONFIRM_Y = 470.0f;
    const float CHARACTER_CONFIRM_WIDTH = 200.0f;
    const float CHARACTER_CONFIRM_HEIGHT = 200.0f / 3.0f;
    GLuint roomGameStartTextureId = 0;
    GLuint roomGameStartHoverTextureId = 0;
    const float ROOM_GAME_START_X = 400.5f;
    const float ROOM_GAME_START_Y = 540.0f;
    const float ROOM_GAME_START_WIDTH = 399.0f;
    const float ROOM_GAME_START_HEIGHT = 399.0f / 3.0f;
    int previewCharacter = -1;
    const float CHARACTER_ARROW_LEFT_X = 265.0f;
    const float CHARACTER_ARROW_RIGHT_X = 515.0f;
    const float CHARACTER_ARROW_Y = 340.0f;
    const float CHARACTER_ARROW_SIZE = 60.0f;
    int roomPointerX = -1;
    int roomPointerY = -1;
    const float ROOM_BACK_X = 40.0f;
    const float ROOM_BACK_Y = 40.0f;
    const float ROOM_BACK_SIZE = 80.0f;
    const float LOGIN_INPUT_X = 420.0f;
    const float LOGIN_INPUT_WIDTH = 360.0f;
    const float LOGIN_NAME_Y = 350.0f;
    const float LOGIN_NAME_HEIGHT = 50.0f;
    const float LOGIN_SERVER_Y = 430.0f;
    const float LOGIN_SERVER_HEIGHT = 45.0f;
    bool textureLoaded = false;
};
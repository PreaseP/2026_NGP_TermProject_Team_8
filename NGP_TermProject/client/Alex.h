#pragma once
#include "Character.h"


namespace Alex {
	class Character {
	public:
		Part gBody, gHead, gArmL, gArmR, gLegL, gLegR;
		GLuint textureID;
		glm::vec3 pos = { 4.5f, 1.5f, 12.0f };
		GLint armState = 0; // 0: IDLE, 1: RUN, 2: CHARGE, 3: LOWERING
		GLfloat armAngle = 0.0f;
		GLfloat armDir = 1.0f; 
		GLint legState = 0; // 0: IDLE, 1: RUN
		GLfloat legAngle = 0.0f; 
		GLfloat legDir = 1.0f; 

		Character(const char* texturePath) {
			textureID = Init::loadTexture(texturePath);

			const float gap = 0.02f; 
			glm::vec3 bodyH(0.3f, 0.35f, 0.15f);        
			glm::vec3 headH(0.25f, 0.25f, 0.25f);       
			glm::vec3 armH(0.09f, 0.35f, 0.12f);       
			glm::vec3 legH(0.12f, 0.35f, 0.12f);        

			UVRect headUVs[] = { {0,8,8,8}, {16,8,8,8}, {8,0,8,8}, {16,0,8,8}, {8,8,8,8}, {24,8,8,8} };
			UVRect bodyUVs[] = { {16,20,4,12}, {28,20,4,12}, {20,16,8,4}, {28,16,8,4}, {20,20,8,12}, {32,20,8,12} };
			UVRect armLUVs[] = { {40,20,4,12}, {52,20,4,12}, {44,16,4,4}, {48,16,4,4}, {44,20,4,12}, {52,20,4,12} };
			UVRect armRUVs[] = { {40,20,4,12}, {52,20,4,12}, {44,16,4,4}, {48,16,4,4}, {44,20,4,12}, {52,20,4,12} };
			UVRect legLUVs[] = { {0,20,4,12}, {8,20,4,12}, {4,16,4,4}, {8,16,4,4}, {4,20,4,12}, {12,20,4,12} };
			UVRect legRUVs[] = { {0,20,4,12}, {8,20,4,12}, {4,16,4,4}, {8,16,4,4}, {4,20,4,12}, {12,20,4,12} };

			const bool headBodyLegFlips[] = { true, true, false, false, true, true };
			const bool armFlips[] = { true, true, false, false, true, false };

			gBody = Init::makeCubePart(bodyH, glm::vec3(0, 0, 0), bodyUVs, headBodyLegFlips, glm::vec3(0));
			glm::vec3 headOffset(0, bodyH.y + headH.y + gap, 0);
			gHead = Init::makeCubePart(headH, headOffset, headUVs, headBodyLegFlips, glm::vec3(0, -headH.y, 0));
			glm::vec3 armLOffset(-(bodyH.x + armH.x + gap), bodyH.y - armH.y, 0);
			glm::vec3 armROffset(+(bodyH.x + armH.x + gap), bodyH.y - armH.y, 0);
			gArmL = Init::makeCubePart(armH, armLOffset, armLUVs, armFlips, glm::vec3(0, +armH.y, 0));
			gArmR = Init::makeCubePart(armH, armROffset, armRUVs, armFlips, glm::vec3(0, +armH.y, 0));
			glm::vec3 legLOffset(-0.12f, -(bodyH.y + legH.y + gap), 0); 
			glm::vec3 legROffset(0.12f, -(bodyH.y + legH.y + gap), 0);
			gLegL = Init::makeCubePart(legH, legLOffset, legLUVs, headBodyLegFlips, glm::vec3(0, +legH.y, 0));
			gLegR = Init::makeCubePart(legH, legROffset, legRUVs, headBodyLegFlips, glm::vec3(0, +legH.y, 0));
		}

		void changeState(int body, int newState) {
			if (body == 0) {
				if (armState != newState) {
					armState = newState;
					if (newState == 0 || newState == 1) armAngle = 0.0f;
					if (newState == 1) armDir = 1.0f;
				}
			}
			else {
				if (legState != newState) {
					legState = newState;
					legAngle = 0.0f;
					if (newState == 1) legDir = -1.0f;
				}
			}
		}

		void enterCharge() {
			armState = 2; // CHARGE
			armAngle = 0.0f;
		}

		void enterThrow() {
			armState = 3; // LOWERING
		}

		void updateAnimation(float dt) {
			const float frameScale = dt / 0.016f;
			switch (armState) {
			case 0: // IDLE
				break;
			case 1: // RUN
				armAngle += armDir * 0.05f * frameScale;
				if (armAngle > glm::radians(60.0f) || armAngle < glm::radians(-60.0f))
					armDir = -armDir;
				break;
			case 2: // CHARGE
				break;
			case 3: // LOWERING
			{
				const float lowerSpeed = 0.25f;
				armAngle += lowerSpeed * frameScale;
				if (armAngle >= 0.0f) {
					armAngle = 0.0f;
				}
			}
			break;
			}

			switch (legState) {
			case 0: // IDLE
				break;
			case 1: // RUN
				legAngle += legDir * 0.05f * frameScale;
				if (legAngle > glm::radians(60.0f) || legAngle < glm::radians(-60.0f))
					legDir = -legDir;
				break;
			}
		}

		void draw(GLuint modelLoc, float facingOffset = 0.0f) {
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, textureID);

			auto drawVAO = [&](const Part& p, const glm::mat4& M) {
				glUniformMatrix4fv(modelLoc, 1, GL_FALSE, &M[0][0]);
				glBindVertexArray(p.vao);
				glDrawArrays(GL_TRIANGLES, 0, p.count);
				glBindVertexArray(0);
				};

			glm::mat4 Mbase = glm::translate(glm::mat4(1.0f), pos);
			Mbase = glm::rotate(Mbase, glm::radians(180.0f + facingOffset), glm::vec3(0, 1, 0));

			float alArm = armAngle;
			float arArm = -alArm;
			if (armState >= 2) arArm = 0.0f;

			float aLeg = std::sin(legAngle) * glm::radians(60.0f);
			aLeg *= -1.0f;

			glm::mat4 Mbody = Mbase * glm::translate(glm::mat4(1.0f), gBody.offset);
			drawVAO(gBody, Mbody);

			glm::mat4 Mhead = Mbase * glm::translate(glm::mat4(1.0f), gHead.offset) * glm::translate(glm::mat4(1.0f), gHead.pivot) * glm::rotate(glm::mat4(1.0f), 0.0f, glm::vec3(0, 1, 0)) * glm::translate(glm::mat4(1.0f), -gHead.pivot);
			drawVAO(gHead, Mhead);

			glm::mat4 Marl = Mbase * glm::translate(glm::mat4(1.0f), gArmL.offset) * glm::translate(glm::mat4(1.0f), gArmL.pivot) * glm::rotate(glm::mat4(1.0f), alArm, glm::vec3(1, 0, 0)) * glm::translate(glm::mat4(1.0f), -gArmL.pivot);
			drawVAO(gArmL, Marl);

			glm::mat4 Marr = Mbase * glm::translate(glm::mat4(1.0f), gArmR.offset) * glm::translate(glm::mat4(1.0f), gArmR.pivot) * glm::rotate(glm::mat4(1.0f), arArm, glm::vec3(1, 0, 0)) * glm::translate(glm::mat4(1.0f), -gArmR.pivot);
			drawVAO(gArmR, Marr);

			glm::mat4 Mll = Mbase * glm::translate(glm::mat4(1.0f), gLegL.offset) * glm::translate(glm::mat4(1.0f), gLegL.pivot) * glm::rotate(glm::mat4(1.0f), aLeg, glm::vec3(1, 0, 0)) * glm::translate(glm::mat4(1.0f), -gLegL.pivot);
			drawVAO(gLegL, Mll);

			glm::mat4 Mlr = Mbase * glm::translate(glm::mat4(1.0f), gLegR.offset) * glm::translate(glm::mat4(1.0f), gLegR.pivot) * glm::rotate(glm::mat4(1.0f), -aLeg, glm::vec3(1, 0, 0)) * glm::translate(glm::mat4(1.0f), -gLegR.pivot);
			drawVAO(gLegR, Mlr);
		}
	};
}

#version 330 core
layout (location = 0) in vec3 aPosition;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aUv;
layout (location = 3) in float aCustom;

uniform mat4 uProjection;
uniform mat4 uView;

out vec3 vWorldPosition;
out vec3 vNormal;
out vec2 vUv;
out float vCustom;

void main()
{
    vWorldPosition = aPosition;
    vNormal = aNormal;
    vUv = aUv;
    vCustom = aCustom;
    gl_Position = uProjection * uView * vec4(aPosition, 1.0);
}

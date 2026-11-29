#version 330 core
in vec3 vWorldPosition;
in vec3 vNormal;
in vec2 vUv;
in float vCustom;

uniform sampler2D uTexture;
uniform int uSurface;
uniform vec3 uCameraPosition;
uniform int uLightCount;
uniform vec3 uLightPositions[16];
uniform float uLightBrightness[16];
uniform float uPanelBrightness[128];
uniform float uFogDensity;
uniform vec3 uFogColor;
uniform vec2 uViewport;

out vec4 FragColor;

float HashNoise(vec2 point)
{
    return fract(sin(dot(point, vec2(127.1, 311.7))) * 43758.5453123);
}

float ValueNoise(vec2 point)
{
    vec2 cell = floor(point);
    vec2 fraction = fract(point);
    fraction = fraction * fraction * (3.0 - 2.0 * fraction);
    float a = HashNoise(cell);
    float b = HashNoise(cell + vec2(1.0, 0.0));
    float c = HashNoise(cell + vec2(0.0, 1.0));
    float d = HashNoise(cell + vec2(1.0, 1.0));
    return mix(mix(a, b, fraction.x), mix(c, d, fraction.x), fraction.y);
}

void main()
{
    vec3 baseColor = texture(uTexture, vUv).rgb;
    vec3 color;

    if (uSurface == 3)
    {
        int lightIndex = clamp(int(vCustom + 0.5), 0, 127);
        float brightness = clamp(uPanelBrightness[lightIndex], 0.0, 1.0);
        // 熄灯后保留黄色灯罩在环境中的自然暗色，而不是把灯板直接乘成纯黑。
        vec3 unlitPanel = baseColor * 0.08 + vec3(0.012, 0.010, 0.006);
        color = mix(unlitPanel, baseColor, brightness);
    }
    else
    {
        if (uSurface == 0 && vCustom > 0.001)
        {
            float stainNoise = ValueNoise(vWorldPosition.xz * 1.65 + vec2(17.3, 9.1));
            float stain = smoothstep(0.52, 0.72, stainNoise) * vCustom * 0.72;
            baseColor = mix(baseColor, vec3(0.12, 0.065, 0.028), stain);
        }

        vec3 normal = normalize(vNormal);
        vec3 viewDirection = normalize(uCameraPosition - vWorldPosition);
        color = baseColor * vec3(0.012, 0.011, 0.009);
        if (uSurface == 2)
        {
            float floorAO = mix(0.70, 1.0, smoothstep(0.0, 0.16, vUv.y));
            float ceilingAO = mix(0.82, 1.0, smoothstep(0.0, 0.10, 1.0 - vUv.y));
            color *= floorAO * ceilingAO;
        }
        else if (uSurface == 1)
        {
            // 荧光灯对吊顶的漫反射回弹，让米黄吊顶在低照度下仍可辨认。
            color += baseColor * vec3(0.075, 0.072, 0.060);
        }
        for (int index = 0; index < 16; ++index)
        {
            if (index >= uLightCount)
            {
                break;
            }
            vec3 toLight = uLightPositions[index] - vWorldPosition;
            float distanceToLight = length(toLight);
            vec3 lightDirection = toLight / max(distanceToLight, 0.001);
            float attenuation = 1.0 / (1.0 + 0.09 * distanceToLight + 0.032 * distanceToLight * distanceToLight);
            float diffuse = max(dot(normal, lightDirection), 0.0);
            vec3 halfwayDirection = normalize(lightDirection + viewDirection);
            float specular = pow(max(dot(normal, halfwayDirection), 0.0), 32.0) * 0.035;
            vec3 lightColor = vec3(1.0, 0.87, 0.58);
            color += (baseColor * diffuse * lightColor + specular * lightColor)
                * attenuation * uLightBrightness[index] * 0.20;
        }
    }

    float viewDistance = length(uCameraPosition - vWorldPosition);
    float fogFactor = exp(-pow(viewDistance * uFogDensity, 2.0));
    color = mix(uFogColor, color, fogFactor);
    vec2 screenPosition = gl_FragCoord.xy / max(uViewport, vec2(1.0)) * 2.0 - 1.0;
    float vignette = 1.0 - smoothstep(0.35, 1.35, length(screenPosition * vec2(0.88, 1.0)));
    color *= mix(0.74, 1.0, vignette);
    color = pow(max(color, vec3(0.0)), vec3(1.0 / 2.2));
    FragColor = vec4(color, 1.0);
}

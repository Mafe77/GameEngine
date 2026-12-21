// Basic Texture Shader

#type vertex
#version 450 core

layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec4 a_Color;
layout(location = 2) in vec2 a_TexCoord;
layout(location = 3) in float a_TexIndex;
layout(location = 4) in float a_TilingFactor;
layout(location = 5) in int a_EntityID;

layout(std140, binding = 0) uniform Camera
{
	mat4 u_ViewProjection;
};

struct VertexOutput
{
	vec4 Color;
	vec2 TexCoord;
	float TilingFactor;
};

layout (location = 0) out VertexOutput Output;
layout (location = 3) out flat float v_TexIndex;
layout (location = 4) out flat int v_EntityID;

void main()
{
	Output.Color = a_Color;
	Output.TexCoord = a_TexCoord;
	Output.TilingFactor = a_TilingFactor;
	v_TexIndex = a_TexIndex;
	v_EntityID = a_EntityID;

	gl_Position = u_ViewProjection * vec4(a_Position, 1.0);
}

#type fragment
#version 450 core

layout(location = 0) out vec4 o_Color;
layout(location = 1) out int o_EntityID;

struct VertexOutput
{
	vec4 Color;
	vec2 TexCoord;
	float TilingFactor;
};

layout (location = 0) in VertexOutput Input;
layout (location = 3) in flat float v_TexIndex;
layout (location = 4) in flat int v_EntityID;

layout (binding = 0) uniform sampler2D u_Textures[32];

// Sharp inside each texel, smoothed over about 1 screen pixel at texel edges
vec4 SampleSharp(sampler2D tex, vec2 uv, vec2 uvWidth)
{
	vec2 texSize = vec2(textureSize(tex, 0));
	vec2 pixel = uv * texSize;
	vec2 width = max(uvWidth * texSize, vec2(0.00001)); // avoid divide by zero

	vec2 seam = floor(pixel + 0.5);
	pixel = seam + clamp((pixel - seam) / width, -0.5, 0.5);

	return texture(tex, pixel / texSize);
}

#define SAMPLE(i) case i: texColor *= SampleSharp(u_Textures[i], uv, uvWidth); break;

void main()
{
	vec4 texColor = Input.Color;

	vec2 uv = Input.TexCoord * Input.TilingFactor;
	vec2 uvWidth = fwidth(uv);

	switch(int(v_TexIndex))
	{
		SAMPLE( 0) SAMPLE( 1) SAMPLE( 2) SAMPLE( 3)
		SAMPLE( 4) SAMPLE( 5) SAMPLE( 6) SAMPLE( 7)
		SAMPLE( 8) SAMPLE( 9) SAMPLE(10) SAMPLE(11)
		SAMPLE(12) SAMPLE(13) SAMPLE(14) SAMPLE(15)
		SAMPLE(16) SAMPLE(17) SAMPLE(18) SAMPLE(19)
		SAMPLE(20) SAMPLE(21) SAMPLE(22) SAMPLE(23)
		SAMPLE(24) SAMPLE(25) SAMPLE(26) SAMPLE(27)
		SAMPLE(28) SAMPLE(29) SAMPLE(30) SAMPLE(31)
	}

	if (texColor.a == 0.0)
		discard;

	o_Color = texColor;
	o_EntityID = v_EntityID;
}
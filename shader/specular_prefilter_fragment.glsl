#version 150 core
#define M_PI 3.141592653589793238

in vec2 fs_ndc;
out vec4 outColor;
uniform sampler2D environment_map;
uniform float filter_roughness;

float radical_inverse(uint bits) {
	bits = (bits << 16u) | (bits >> 16u);
	bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
	bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
	bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
	bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
	return float(bits) * 2.3283064365386963e-10;
}

vec3 sample_environment(vec3 direction, float lod) {
	vec2 uv = vec2(atan(direction.z, direction.x) / (2.0 * M_PI) + 0.5,
		0.5 - asin(clamp(direction.y, -1.0, 1.0)) / M_PI);
	vec3 color = textureLod(environment_map, uv, lod).rgb;
	color.r = color.r == color.r ? color.r : 0.0;
	color.g = color.g == color.g ? color.g : 0.0;
	color.b = color.b == color.b ? color.b : 0.0;
	return clamp(color, vec3(0.0), vec3(65504.0));
}

void main() {
	vec2 uv = fs_ndc * 0.5 + 0.5;
	float longitude = (uv.x - 0.5) * 2.0 * M_PI;
	float latitude = (0.5 - uv.y) * M_PI;
	vec3 normal = vec3(cos(latitude) * cos(longitude), sin(latitude), cos(latitude) * sin(longitude));
	if (filter_roughness < 0.001) {
		outColor = vec4(sample_environment(normal, 0.0), 1.0);
		return;
	}
	vec3 reference = abs(normal.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0);
	vec3 tangent = normalize(cross(reference, normal));
	vec3 bitangent = cross(normal, tangent);
	float alpha = filter_roughness * filter_roughness;
	float alpha_squared = alpha * alpha;
	vec3 result = vec3(0.0);
	float total_weight = 0.0;
	const uint sample_count = 128u;
	ivec2 texture_size = textureSize(environment_map, 0);
	for (uint sample_index = 0u; sample_index < sample_count; ++sample_index) {
		vec2 random = vec2(float(sample_index) / float(sample_count), radical_inverse(sample_index));
		float phi = 2.0 * M_PI * random.x;
		float cos_theta = sqrt((1.0 - random.y) / (1.0 + (alpha_squared - 1.0) * random.y));
		float sin_theta = sqrt(max(1.0 - cos_theta * cos_theta, 0.0));
		vec3 half_vector = normalize(tangent * (cos(phi) * sin_theta) + bitangent * (sin(phi) * sin_theta) + normal * cos_theta);
		vec3 light = normalize(2.0 * dot(normal, half_vector) * half_vector - normal);
		float normal_light = max(dot(normal, light), 0.0);
		if (normal_light > 0.0) {
			float normal_half = max(dot(normal, half_vector), 0.0);
			float denominator = normal_half * normal_half * (alpha_squared - 1.0) + 1.0;
			float distribution = alpha_squared / max(M_PI * denominator * denominator, 1e-8);
			float pdf = max(distribution * 0.25, 1e-6);
			float texel_solid_angle = 2.0 * M_PI * M_PI * max(sqrt(max(1.0 - light.y * light.y, 0.0)), 0.01) /
				float(texture_size.x * texture_size.y);
			float sample_solid_angle = 1.0 / (float(sample_count) * pdf);
			float lod = max(0.0, 0.5 * log2(sample_solid_angle / texel_solid_angle));
			result += sample_environment(light, lod) * normal_light;
			total_weight += normal_light;
		}
	}
	outColor = vec4(result / max(total_weight, 1e-6), 1.0);
}
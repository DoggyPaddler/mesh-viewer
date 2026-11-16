#version 150 core
#define M_PI 3.141592653589793238

in vec2 fs_ndc;
out vec4 outColor;
uniform sampler2D environment_map;

vec3 sanitize_hdr(vec3 color) {
	color.r = (color.r == color.r) ? color.r : 0.0;
	color.g = (color.g == color.g) ? color.g : 0.0;
	color.b = (color.b == color.b) ? color.b : 0.0;
	return clamp(color, vec3(0.0), vec3(65504.0));
}

vec3 sample_environment(vec3 direction) {
	vec2 uv = vec2(atan(direction.z, direction.x) / (2.0 * M_PI) + 0.5,
		0.5 - asin(clamp(direction.y, -1.0, 1.0)) / M_PI);
	uv.x = fract(uv.x + 1.0);
	vec3 primary = sanitize_hdr(textureLod(environment_map, uv, 8.0).rgb);
	ivec2 tex_size = textureSize(environment_map, 0);
	float seam_width = max(1.5 / float(max(tex_size.x, 1)), 0.001);
	float edge_distance = min(uv.x, 1.0 - uv.x);
	if (edge_distance < seam_width) {
		vec2 opposite_uv = vec2(fract(1.0 - uv.x), uv.y);
		vec3 opposite = sanitize_hdr(textureLod(environment_map, opposite_uv, 8.0).rgb);
		primary = mix(primary, opposite, 1.0 - smoothstep(0.0, seam_width, edge_distance));
	}
	return primary;
}

void main() {
	vec2 uv = fs_ndc * 0.5 + 0.5;
	float longitude = (uv.x - 0.5) * 2.0 * M_PI;
	float latitude = (0.5 - uv.y) * M_PI;
	vec3 normal = vec3(cos(latitude) * cos(longitude), sin(latitude), cos(latitude) * sin(longitude));
	vec3 reference = abs(normal.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0);
	vec3 tangent = normalize(cross(reference, normal));
	vec3 bitangent = cross(normal, tangent);
	vec3 irradiance = vec3(0.0);
	for (int ring = 0; ring < 4; ++ring) {
		float radius = sqrt((float(ring) + 0.5) / 4.0);
		float height = sqrt(1.0 - radius * radius);
		for (int sample_index = 0; sample_index < 12; ++sample_index) {
			float angle = 2.0 * M_PI * (float(sample_index) + 0.5 * float(ring % 2)) / 12.0;
			vec3 direction = tangent * (radius * cos(angle)) + bitangent * (radius * sin(angle)) + normal * height;
			irradiance += sample_environment(direction);
		}
	}
	outColor = vec4(irradiance / 48.0, 1.0);
}
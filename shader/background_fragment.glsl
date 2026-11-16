#version 150 core
#define M_PI 3.141592653589793238

in vec2 fs_ndc;
out vec4 outColor;

uniform mat4 inv_view_proj;
uniform vec3 camera_pos;
uniform sampler2D environment_map;
uniform float environment_zoom;

vec3 sanitize_hdr(vec3 color) {
	vec3 c = color;
	c.r = (c.r == c.r) ? c.r : 0.0;
	c.g = (c.g == c.g) ? c.g : 0.0;
	c.b = (c.b == c.b) ? c.b : 0.0;
	return clamp(c, vec3(0.0), vec3(65504.0));
}

vec3 sample_environment_seamless(vec2 uv) {
	vec2 uv_dx = dFdx(uv);
	vec2 uv_dy = dFdy(uv);
	uv_dx.x -= round(uv_dx.x);
	uv_dy.x -= round(uv_dy.x);
	uv.x = fract(uv.x + 1.0);
	vec3 primary = sanitize_hdr(textureGrad(environment_map, uv, uv_dx, uv_dy).rgb);

	ivec2 tex_size = textureSize(environment_map, 0);
	float seam_width = max(1.5 / float(max(tex_size.x, 1)), 0.001);
	float edge_distance = min(uv.x, 1.0 - uv.x);
	if (edge_distance >= seam_width) {
		return primary;
	}

	vec2 opposite_uv = vec2(fract(1.0 - uv.x), uv.y);
	vec3 opposite = sanitize_hdr(textureGrad(environment_map, opposite_uv,
		vec2(-uv_dx.x, uv_dx.y), vec2(-uv_dy.x, uv_dy.y)).rgb);
	float seam_blend = 1.0 - smoothstep(0.0, seam_width, edge_distance);
	return mix(primary, opposite, seam_blend);
}

vec3 reinhard_white_tonemap(vec3 color, float white_point) {
	vec3 safe_color = max(color, vec3(0.0));
	float wp2 = max(white_point * white_point, 1e-4);
	return (safe_color * (vec3(1.0) + safe_color / wp2)) / (vec3(1.0) + safe_color);
}

void main() {
	vec2 zoomed_ndc = fs_ndc * environment_zoom;
	vec4 world = inv_view_proj * vec4(zoomed_ndc, 1.0, 1.0);
	vec3 direction = normalize(world.xyz / world.w - camera_pos);
	vec2 uv = vec2(atan(direction.z, direction.x) / (2.0 * M_PI) + 0.5,
				   0.5 - asin(clamp(direction.y, -1.0, 1.0)) / M_PI);
	vec3 color = sample_environment_seamless(uv);
	color = reinhard_white_tonemap(color, 6.0);
	outColor = vec4(pow(max(color, vec3(0.0)), vec3(1.0 / 2.2)), 1.0);
}

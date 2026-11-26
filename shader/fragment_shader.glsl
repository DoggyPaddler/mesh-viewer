#version 150 core
#define M_PI 3.141592653589793238

out vec4 outColor;
in vec3 fs_vn;
in vec2 fs_text_coord;
in vec3 fs_fn;
in vec3 fs_tangt;
in vec4 fs_pos;
in float fs_ao;

uniform mat4 view;
uniform mat4 camera;
uniform mat4 proj;
uniform vec3 diffuse;
uniform vec3 specular;
uniform vec3 ambient;
uniform vec3 pbr_ambient;
uniform vec3 light_pos;
uniform vec3 camera_pos;
uniform float p;
uniform float kg;
uniform float roughness;
uniform float metallic;
uniform float light_intensity;
uniform int render_mode;
uniform int useTex;
uniform int use_gltf_material;
uniform sampler2D gltf_base_color_map;
uniform sampler2D gltf_normal_map;
uniform sampler2D gltf_metallic_roughness_map;
uniform sampler2D gltf_occlusion_map;
uniform vec4 gltf_base_color_factor;
uniform float gltf_metallic_factor;
uniform float gltf_roughness_factor;
uniform float gltf_normal_scale;
uniform float gltf_occlusion_strength;
uniform int use_environment_map;
uniform sampler2D environment_map;
uniform sampler2D environment_irradiance_map;
uniform int use_environment_irradiance_map;
uniform sampler2D environment_specular_map;
uniform int use_environment_specular_map;

uniform sampler2D tex_normal1;
uniform sampler2D tex_normal2;
uniform sampler2D tex_normal3;
uniform sampler2D tex_normal4;
uniform sampler2D tex_normal5;

float ni = 1.0;
float nt = 2.0;
float alpha = 1.0;

vec3 blinn_phong(vec3 ka, vec3 kd, vec3 ks, float p, vec3 n, vec3 v, vec3 l, float light_strength) {
	vec3 I = vec3(light_strength, light_strength, light_strength);
	float factor = max(dot(n, l), 0.0);
	vec3 diffuse = factor * I * kd;

	vec3 h = normalize(v + l);
	factor = pow(max(dot(n, h), 0.0), p);
	vec3 specular = factor * I * ks;

	vec3 ambient = ka;
	return ambient + diffuse + specular;
}

vec3 ShadePBRSpecular(vec3 C_diff, vec3 F0, float a, vec3 N, vec3 L, vec3 V) {
	vec3 new_C_diff = C_diff * (1 - F0);
	float new_a = pow((1 - a), 2);

	vec3 H = normalize(V + L);

	float dotVH = max(dot(V, H), 1e-6);
    float dotNL = max(dot(N, L), 1e-6); // n*wi: light to p
    float dotNV = max(dot(N, V), 1e-6); // n*wo: p to viewer
    float dotNH = max(dot(N, H), 1e-6);

    vec3 F = F0 + (1-F0) * pow((1-dotVH), 10);

    float a2 = new_a * new_a;
    float denom = dotNH * dotNH * (a2 - 1.0) + 1.0;
    float D = a2 / (denom * denom * M_PI);

    float denom1 = dotNL * sqrt(dotNV * dotNV * (1 - a2) + a2);
    float denom2 = dotNV * sqrt(dotNL * dotNL * (1 - a2) + a2);
    float Vis = 0.01 / (denom1 + denom2);
    vec3 spec = F * Vis * D; // fr

	vec3 diff = (1-F) * new_C_diff * 0.31830988618379067154; // Rd / pi
    vec3 shade_pbr = (diff + spec) * dotNL; // 

	return shade_pbr;
}

vec3 ShadePBRSpecularV2(vec3 C_diff, vec3 C_spc, float a, vec3 N, vec3 L, vec3 V) {
	vec3 H = normalize(V + L);

	float dotVH = max(dot(V, H), 1e-6);
	float dotNL = max(dot(N, L), 1e-6); // n*wi: light to p
	float dotNV = max(dot(N, V), 1e-6); // n*wo: p to viewer
	float dotNH = max(dot(N, H), 1e-6);

	//float m = a * 100;
	vec3 diffuse = C_diff;

	//float D = pow(dotNH, m) * ((m + 8) / (8 * M_PI));

	float r2 = pow((1 - a), 2);
    float denom = dotNH * dotNH * (r2 - 1.0) + 1.0;
    float D = r2 / (denom * denom * M_PI);

    float k = pow((1 - a) + 1, 2)/8.0;
    float denom1 = dotNL / (k + (1-k) * dotNL);
    float denom2 = dotNV / (k + (1-k) * dotNV);

	//float Vis = 1;
	float Vis = (denom1 * denom2) / (4 * dotNL * dotNV);
	vec3 F0 = C_spc + (1-C_spc) * pow((1-dotVH), 5);;
	vec3 specular = Vis * D * F0;

	return dotNL * (diffuse + specular);
}

vec3 ShadePBRMetallic(vec3 base_color, float metallic_value, float roughness_value,
					 vec3 N, vec3 L, vec3 V) {
	float dotNL = dot(N, L);
	float dotNV = dot(N, V);
	if (dotNL <= 0.0 || dotNV <= 0.0)
		return vec3(0.0);

	vec3 H = normalize(V + L);
	float dotNH = max(dot(N, H), 0.0);
	float dotVH = max(dot(V, H), 0.0);
	float r = max(roughness_value, 0.04);
	float alpha2 = r * r * r * r;
	float denom = dotNH * dotNH * (alpha2 - 1.0) + 1.0;
	float D = alpha2 / max(M_PI * denom * denom, 1e-6);

	float k = (r + 1.0) * (r + 1.0) / 8.0;
	float Gv = dotNV / (dotNV * (1.0 - k) + k);
	float Gl = dotNL / (dotNL * (1.0 - k) + k);
	float G = Gv * Gl;

	vec3 F0 = mix(vec3(0.04), base_color, metallic_value);
	vec3 F = F0 + (vec3(1.0) - F0) * pow(1.0 - dotVH, 5.0);
	vec3 specular_brdf = (D * G * F) / max(4.0 * dotNV * dotNL, 1e-6);
	vec3 diffuse_brdf = (vec3(1.0) - F) * (1.0 - metallic_value) * base_color / M_PI;
	return (diffuse_brdf + specular_brdf) * dotNL;
}

vec2 environment_uv(vec3 direction) {
	direction = normalize(direction);
	return vec2(
		atan(direction.z, direction.x) / (2.0 * M_PI) + 0.5,
		0.5 - asin(clamp(direction.y, -1.0, 1.0)) / M_PI);
}

vec3 sanitize_hdr(vec3 color) {
	vec3 c = color;
	c.r = (c.r == c.r) ? c.r : 0.0;
	c.g = (c.g == c.g) ? c.g : 0.0;
	c.b = (c.b == c.b) ? c.b : 0.0;
	return clamp(c, vec3(0.0), vec3(65504.0));
}

vec3 sample_environment_seamless(vec2 uv, float lod) {
	uv.x = fract(uv.x + 1.0);
	vec3 primary = sanitize_hdr(textureLod(environment_map, uv, lod).rgb);

	ivec2 tex_size = textureSize(environment_map, 0);
	float seam_width = max(1.5 / float(max(tex_size.x, 1)), 0.001);
	float edge_distance = min(uv.x, 1.0 - uv.x);
	if (edge_distance >= seam_width) {
		return primary;
	}

	vec2 opposite_uv = vec2(fract(1.0 - uv.x), uv.y);
	vec3 opposite = sanitize_hdr(textureLod(environment_map, opposite_uv, lod).rgb);
	float seam_blend = 1.0 - smoothstep(0.0, seam_width, edge_distance);
	return mix(primary, opposite, seam_blend);
}

vec3 sample_environment(vec3 direction, float lod) {
	return sample_environment_seamless(environment_uv(direction), lod);
}

vec3 sample_diffuse_environment(vec3 normal) {
	if (use_environment_irradiance_map == 1) {
		return sanitize_hdr(textureLod(environment_irradiance_map, environment_uv(normal), 0.0).rgb);
	}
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
			irradiance += sample_environment(direction, 8.0);
		}
	}
	return irradiance / 48.0;
}

vec3 compress_hdr_highlights(vec3 color, float knee, float strength) {
	vec3 safe_color = max(color, vec3(0.0));
	float luma = dot(safe_color, vec3(0.2126, 0.7152, 0.0722));
	if (luma <= knee) {
		return safe_color;
	}
	float over = luma - knee;
	float scale = 1.0 / (1.0 + over * strength);
	return safe_color * scale;
}

vec3 reinhard_white_tonemap(vec3 color, float white_point) {
	vec3 safe_color = max(color, vec3(0.0));
	float wp2 = max(white_point * white_point, 1e-4);
	return (safe_color * (vec3(1.0) + safe_color / wp2)) / (vec3(1.0) + safe_color);
}

void main() {
	vec3 texture_color = texture(tex_normal1, fs_text_coord).xyz;
	vec3 texture_glossiness = texture(tex_normal3, fs_text_coord).xyz;
	vec3 texture_specular = texture(tex_normal4, fs_text_coord).xyz;
	vec3 texture_normal = texture(tex_normal2, fs_text_coord).xyz;
	float surface_metallic = metallic;
	float surface_roughness = roughness;
	float material_occlusion = 1.0;
	bool surface_has_texture = useTex == 1;
	if (use_gltf_material == 1) {
		texture_color = texture(gltf_base_color_map, fs_text_coord).rgb * gltf_base_color_factor.rgb;
		texture_normal = texture(gltf_normal_map, fs_text_coord).xyz;
		texture_normal.xy = (texture_normal.xy * 2.0 - 1.0) * gltf_normal_scale;
		texture_normal.z = texture_normal.z * 2.0 - 1.0;
		texture_normal = normalize(texture_normal);
		vec3 metallic_roughness_sample = texture(gltf_metallic_roughness_map, fs_text_coord).rgb;
		surface_roughness = clamp(metallic_roughness_sample.g * gltf_roughness_factor, 0.04, 1.0);
		surface_metallic = clamp(metallic_roughness_sample.b * gltf_metallic_factor, 0.0, 1.0);
		float sampled_occlusion = texture(gltf_occlusion_map, fs_text_coord).r;
		material_occlusion = mix(1.0, sampled_occlusion, gltf_occlusion_strength);
		surface_has_texture = true;
	}

	vec3 kd = diffuse/255.0;
	//vec3 kd = texture_color.xyz;
	vec3 ka = ambient/(10 * 255.0);
	vec3 ks = specular/255.0;

	vec3 bi_norm = cross(fs_vn, fs_tangt);
	mat3 toTangentSpc = mat3(
						fs_tangt.x, bi_norm.x, fs_vn.x,
						fs_tangt.y, bi_norm.y, fs_vn.y,
						fs_tangt.z, bi_norm.z, fs_vn.z);
	if (use_gltf_material == 0)
		texture_normal = normalize(texture_normal * 2.0 - 1.0);


	vec3 light_d = normalize(light_pos - fs_pos.xyz);
	vec3 view_d = normalize(camera_pos - fs_pos.xyz);
	float r = length(light_pos - fs_pos.xyz);
	vec3 L = light_d;
	vec3 V = view_d;
	float radiance = min(1.0 / (r * r / 1e3), 8.0); // r2
	radiance = max(radiance, 5.0);
	float point_light_strength = use_environment_map == 1 ? 0.0 : light_intensity * 0.02;


	vec3 vertex_normal_3d = normalize(fs_vn);
	vec3 tngt_light = toTangentSpc * light_d;
	vec3 tngt_view = toTangentSpc * view_d;

	if (render_mode == 0) {
		if (surface_has_texture) {
			outColor = vec4(blinn_phong(ka, texture_color, texture_specular, p, normalize(texture_normal), tngt_view, tngt_light, point_light_strength), 1.0);
			//outColor = vec4(1.0, 1.0, 1.0, 1.0);
		} else {
			outColor = vec4(blinn_phong(ka, kd, ks, p, normalize(vertex_normal_3d), view_d, light_d, point_light_strength), 1.0);
			//outColor = vec4(1.0, 1.0, 1.0, 1.0);
		}
	} else if (render_mode == 1) {
		if (surface_has_texture) {
			//outColor = vec4(ShadePBRSpecularV2(texture_color, pow(texture_specular, vec3(1/1.2, 1/1.2, 1/1.2)), texture_glossiness.x * 1.1, texture_normal, toTangentSpc * light_d, toTangentSpc * light_d), 1.0);
			
			//outColor = vec4(ShadePBRSpecularV2(texture_color, pow(abs(texture_specular - 0.05), vec3(1/1.0, 1/1.0, 1/1.0)), texture_glossiness.x * 1.1, texture_normal, toTangentSpc * light_d, toTangentSpc * light_d), 1.0);

			vec3 ambient_light = (pbr_ambient / 255.0) * texture_color;
			vec3 direct_spec = ShadePBRSpecularV2(texture_color, abs(texture_specular - 0.05), texture_glossiness.x * 1.1, texture_normal, tngt_light, tngt_view);
			float direct_spec_boost = 1.0 + 0.15 * smoothstep(0.05, 0.8, max(max(texture_specular.r, texture_specular.g), texture_specular.b));
			vec3 direct_light = point_light_strength * direct_spec * direct_spec_boost;
			outColor = vec4(ambient_light + direct_light, 1.0);
			//outColor = vec4(texture(tex_normal4, fs_text_coord).xyz, 1.0);
			
			//outColor = vec4(ShadePBRSpecularV2(kd, ks, kg/100.0, texture_normal, toTangentSpc * light_d, toTangentSpc * light_d), 1.0);
		} else {
			vec3 ambient_light = (pbr_ambient / 255.0) * kd;
			vec3 direct_spec = ShadePBRSpecularV2(kd, ks, kg/100.0, normalize(vertex_normal_3d), light_d, view_d);
			float direct_spec_boost = 1.0 + 0.12 * smoothstep(0.05, 0.8, max(max(ks.r, ks.g), ks.b));
			vec3 direct_light = point_light_strength * direct_spec * direct_spec_boost;
			outColor = vec4(ambient_light + direct_light, 1.0);
		}
	} else {
		if (surface_has_texture) {
			vec3 ambient_light = (pbr_ambient / 255.0) * texture_color;
			vec3 direct_spec = ShadePBRMetallic(
				texture_color, surface_metallic, surface_roughness, normalize(texture_normal), tngt_light, tngt_view);
			float direct_spec_boost = mix(1.08, 1.35, clamp(surface_metallic, 0.0, 1.0));
			vec3 direct_light = point_light_strength * direct_spec * direct_spec_boost;
			outColor = vec4(ambient_light + direct_light, 1.0);
		} else {
			vec3 ambient_light = (pbr_ambient / 255.0) * kd;
			vec3 direct_spec = ShadePBRMetallic(
				kd, metallic, roughness, normalize(vertex_normal_3d), light_d, view_d);
			float direct_spec_boost = mix(1.08, 1.35, clamp(metallic, 0.0, 1.0));
			vec3 direct_light = point_light_strength * direct_spec * direct_spec_boost;
			outColor = vec4(ambient_light + direct_light, 1.0);
		}
	}

	if (use_environment_map == 1) {
		float ambient_occlusion = clamp(fs_ao, 0.0, 1.0);
		outColor.rgb *= ambient_occlusion;
		vec3 normal = normalize(vertex_normal_3d);
		if (surface_has_texture) {
			vec3 tangent = normalize(fs_tangt - dot(fs_tangt, normal) * normal);
			vec3 bitangent = normalize(cross(normal, tangent));
			mat3 tangent_to_world = mat3(tangent, bitangent, normal);
			normal = normalize(tangent_to_world * texture_normal);
		}
		vec3 base_color = surface_has_texture ? texture_color : kd;
		// float material_color_floor = render_mode == 0 ? 0.18 : 0.10;
		// outColor.rgb += base_color * material_color_floor * ambient_occlusion;

		float reflection_roughness;
		vec3 f0;
		if (render_mode == 2) {
			reflection_roughness = surface_roughness;
			f0 = mix(vec3(0.04), base_color, surface_metallic);
		} else if (render_mode == 1) {
			reflection_roughness = surface_has_texture
				? clamp(1.0 - texture_glossiness.x * 1.1, 0.0, 1.0)
				: clamp(1.0 - kg / 100.0, 0.0, 1.0);
			f0 = surface_has_texture ? clamp(abs(texture_specular - vec3(0.05)), 0.0, 1.0) : ks;
		} else {
			reflection_roughness = clamp(sqrt(2.0 / (max(p, 1.0) + 2.0)), 0.08, 1.0);
			f0 = surface_has_texture ? clamp(texture_specular, 0.0, 1.0) : ks;
		}
		float specular_strength = max(max(f0.r, f0.g), f0.b);
		float glossiness = 1.0 - reflection_roughness;
		float reflective_material = clamp(specular_strength * glossiness, 0.0, 1.0);
		float pbr_metal_proxy = 0.0;
		if (render_mode == 1) {
			pbr_metal_proxy = smoothstep(0.35, 0.98, specular_strength) * smoothstep(0.20, 0.95, glossiness);
		}
		float environment_diffuse_weight = mix(0.10, 0.65,
			smoothstep(0.03, 0.65, reflective_material));
		float diffuse_weight = render_mode == 2
			? 1.0 - surface_metallic
			: (render_mode == 1 ? mix(1.0, 0.58, smoothstep(0.05, 0.8, reflective_material)) : 1.0);
		if (render_mode == 1) {
			diffuse_weight *= mix(1.0, 0.45, pbr_metal_proxy);
		}
		vec3 environment_diffuse_sample = sample_diffuse_environment(normal);
		environment_diffuse_sample = compress_hdr_highlights(environment_diffuse_sample, 1.2, 0.45);
		float environment_diffuse_luma = dot(environment_diffuse_sample, vec3(0.2126, 0.7152, 0.0722));
		float env_max = max(max(environment_diffuse_sample.r, environment_diffuse_sample.g), environment_diffuse_sample.b);
		float env_min = min(min(environment_diffuse_sample.r, environment_diffuse_sample.g), environment_diffuse_sample.b);
		float env_saturation = (env_max > 1e-5) ? (env_max - env_min) / env_max : 0.0;
		float bright_saturated = smoothstep(0.65, 2.8, environment_diffuse_luma) * smoothstep(0.18, 0.92, env_saturation);
		float blue_dominance = smoothstep(0.04, 0.55,
			environment_diffuse_sample.b - max(environment_diffuse_sample.r, environment_diffuse_sample.g));
		float sky_cast = bright_saturated * blue_dominance;
		float diffuse_desaturate = clamp(0.24 + 0.28 * bright_saturated + 0.36 * sky_cast, 0.0, 0.92);
		environment_diffuse_sample = mix(environment_diffuse_sample, vec3(environment_diffuse_luma), diffuse_desaturate);
		environment_diffuse_weight *= mix(1.0, 0.62, sky_cast);
		environment_diffuse_weight *= mix(1.0, 0.80, bright_saturated * (1.0 - pbr_metal_proxy));
		vec3 environment_diffuse = environment_diffuse_sample * base_color *
			diffuse_weight * environment_diffuse_weight * ambient_occlusion;
		environment_diffuse = compress_hdr_highlights(environment_diffuse, 0.65, 0.95);

		vec3 reflection_direction = reflect(-view_d, normal);
		float reflection_lod = mix(8.0, 10.0, clamp(reflection_roughness, 0.0, 1.0));
		if (render_mode == 1) {
			// Keep sharper reflections in PBR Basic so metallic-looking maps retain edge highlights.
			reflection_lod = mix(1.2, 7.2, clamp(reflection_roughness, 0.0, 1.0));
		}
		vec3 environment_reflection;
		if (use_environment_specular_map == 1) {
			float filtered_lod = clamp(reflection_roughness, 0.0, 1.0) * 5.0;
			environment_reflection = sanitize_hdr(textureLod(environment_specular_map, environment_uv(reflection_direction), filtered_lod).rgb);
		} else {
			environment_reflection = sample_environment(reflection_direction, reflection_lod);
		}
		vec3 raw_environment_reflection = environment_reflection;
		float reflective_response = smoothstep(0.06, 0.85, reflective_material);
		float metallic_response = render_mode == 2 ? clamp(surface_metallic, 0.0, 1.0) : 0.0;
		float pbr_specular_response = render_mode == 1
			? smoothstep(0.10, 0.95, specular_strength) * smoothstep(0.12, 0.95, glossiness)
			: 0.0;
		float specular_preserve = max(metallic_response, max(reflective_response * 0.65, pbr_specular_response * 0.92));
		float reflection_knee = mix(1.0, 2.6, specular_preserve);
		float reflection_compress_strength = mix(0.8, 0.26, specular_preserve);
		environment_reflection = compress_hdr_highlights(
			environment_reflection, reflection_knee, reflection_compress_strength);
		float view_facing = max(dot(normal, view_d), 0.0);
		if (render_mode == 1) {
			float metal_tint = 0.85 * pbr_metal_proxy;
			vec3 tinted_f0 = max(f0, base_color * 0.82);
			f0 = mix(f0, tinted_f0, metal_tint);
		}
		vec3 fresnel = f0 + (vec3(1.0) - f0) * pow(1.0 - view_facing, 5.0);
		float reflection_weight = mix(0.05, 1.0,
			smoothstep(0.03, 0.65, reflective_material));
		if (render_mode == 1) {
			reflection_weight *= mix(1.08, 1.28, smoothstep(0.05, 0.8, reflective_material));
			reflection_weight *= mix(1.0, 1.45, pbr_metal_proxy);
		}
		float environment_specular_boost = 1.0;
		float environment_specular_scale = 0.04;
		if (render_mode == 2) {
			environment_specular_boost = mix(1.15, 1.45, clamp(surface_metallic, 0.0, 1.0));
			environment_specular_scale = mix(0.042, 0.052, clamp(surface_metallic, 0.0, 1.0));
		} else if (render_mode == 1) {
			environment_specular_boost = mix(1.12, 1.55,
				smoothstep(0.05, 0.75, reflective_material));
			environment_specular_scale = mix(0.042, 0.052,
				smoothstep(0.05, 0.75, reflective_material));
			environment_specular_boost *= mix(1.0, 1.35, pbr_metal_proxy);
			environment_specular_scale *= mix(1.0, 1.35, pbr_metal_proxy);
		}
		float f0_luma = max(dot(f0, vec3(0.2126, 0.7152, 0.0722)), 1e-4);
		vec3 f0_hue = clamp(f0 / f0_luma, vec3(0.0), vec3(2.0));
		float specular_tint_strength = 0.18;
		if (render_mode == 2) {
			specular_tint_strength = mix(0.35, 0.85, clamp(surface_metallic, 0.0, 1.0));
		} else if (render_mode == 1) {
			specular_tint_strength = mix(0.30, 0.82, pbr_metal_proxy);
		}
		vec3 specular_tint = mix(vec3(1.0), f0_hue, specular_tint_strength);
		vec3 environment_specular = environment_reflection * fresnel * reflection_weight * environment_specular_scale * environment_specular_boost;
		environment_specular *= specular_tint;
		if (render_mode == 1) {
			float grazing = pow(1.0 - view_facing, 3.0);
			float rim_weight = smoothstep(0.22, 0.95, pbr_specular_response);
			vec3 rim_reflection = compress_hdr_highlights(raw_environment_reflection, 3.2, 0.12) *
				fresnel * grazing * rim_weight * mix(0.022, 0.038, pbr_metal_proxy);
			environment_specular += rim_reflection;

			// Recover sun-hit highlights in PBR Basic: very bright HDR texels should create a sharper spec peak.
			float raw_reflection_luma = dot(max(raw_environment_reflection, vec3(0.0)), vec3(0.2126, 0.7152, 0.0722));
			float hotspot = smoothstep(1.4, 7.5, raw_reflection_luma);
			float hotspot_gloss = smoothstep(0.35, 0.98, glossiness);
			float hotspot_weight = hotspot * hotspot_gloss * pbr_specular_response;
			vec3 sun_peak_reflection = compress_hdr_highlights(raw_environment_reflection, 6.5, 0.07);
			vec3 hotspot_specular = sun_peak_reflection * fresnel * hotspot_weight * mix(0.0, 0.22, pbr_metal_proxy + 0.35 * (1.0 - pbr_metal_proxy));
			environment_specular += hotspot_specular;
		}
		float contribution_knee = mix(0.85, 1.75, specular_preserve);
		float contribution_compress_strength = mix(0.52, 0.20, specular_preserve);
		if (render_mode == 1) {
			contribution_knee += 0.35 * pbr_specular_response;
			contribution_compress_strength *= mix(1.0, 0.78, pbr_specular_response);
			contribution_knee += 0.45 * pbr_metal_proxy;
			contribution_compress_strength *= mix(1.0, 0.82, pbr_metal_proxy);
		}
		vec3 environment_contribution;
		if (render_mode == 1) {
			vec3 compressed_diffuse = compress_hdr_highlights(environment_diffuse, 0.75, 0.95);
			float strong_spec_luma = dot(max(environment_specular, vec3(0.0)), vec3(0.2126, 0.7152, 0.0722));
			float spec_hotspot_relax = smoothstep(0.35, 2.2, strong_spec_luma);
			vec3 compressed_specular = compress_hdr_highlights(
				environment_specular,
				contribution_knee + mix(0.75, 1.75, spec_hotspot_relax),
				contribution_compress_strength * mix(0.55, 0.28, spec_hotspot_relax));
			environment_contribution = compressed_diffuse + compressed_specular;
		} else {
			environment_contribution = compress_hdr_highlights(
				environment_diffuse + environment_specular,
				contribution_knee,
				contribution_compress_strength);
		}
		outColor.rgb += max(environment_contribution, vec3(0.0)) * 0.6;

		vec3 mapped_color = max(outColor.rgb, vec3(0.0));
		mapped_color = reinhard_white_tonemap(mapped_color, 4.0);
		vec3 highlight_over = max(mapped_color - vec3(0.8), vec3(0.0));
		mapped_color = min(mapped_color, vec3(0.8)) + highlight_over / (vec3(1.0) + highlight_over / 0.2);
		outColor.rgb = pow(mapped_color, vec3(1.0 / 2.2));
	}
	if (use_gltf_material == 1)
		outColor.rgb *= material_occlusion;

	//outColor = vec4(blinn_phong(ka, kd, ks, p, normalize(vertex_normal_3d), light_d, light_d), 1.0);
	//outColor = vec4(ShadePBRSpecular(kd, ks, 0.9, normalize(vertex_normal_3d), light_d, light_d) * radiance, 1.0);
	//outColor = vec4(ShadePBRSpecular(texture_color, texture_specular, texture_glossiness.x, texture_normal, toTangentSpc * L, toTangentSpc * V) * radiance, 1.0);
	//outColor = vec4(blinn_phong(ka, kd, ks, p, normalize(texture_normal), toTangentSpc * light_d, toTangentSpc * light_d), 1.0);
}

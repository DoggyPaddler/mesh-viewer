#include <OpenEXR/ImfArray.h>
#include <OpenEXR/ImfRgbaFile.h>
#include "Editor.h"
#include <nanogui/common.h>
// #include "fileDialog.mm"
#include <CoreFoundation/CoreFoundation.h>
#include <objc/objc.h>
#include <objc/objc-runtime.h>
#include <iostream>
#include <algorithm>
#include <SOIL/SOIL.h>

static unsigned int uploadGltfTexture(const std::vector<unsigned char> &encoded,
							  const unsigned char fallback[4], bool srgb) {
	unsigned int texture = 0;
	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	int width = 1, height = 1, channels = 4;
	unsigned char *pixels = nullptr;
	if (!encoded.empty()) {
		pixels = SOIL_load_image_from_memory(encoded.data(), (int)encoded.size(),
			&width, &height, &channels, SOIL_LOAD_RGBA);
	}
	const unsigned char *data = pixels != nullptr ? pixels : fallback;
	glTexImage2D(GL_TEXTURE_2D, 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8,
		width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
	glGenerateMipmap(GL_TEXTURE_2D);
	if (pixels != nullptr) SOIL_free_image_data(pixels);
	return texture;
}

static void uploadGltfMaterial(Mesh &mesh) {
	if (!mesh.gltf_material.present || mesh.gltf_texture_ids[0] != 0) return;
	const unsigned char white[4] = {255, 255, 255, 255};
	const unsigned char flat_normal[4] = {128, 128, 255, 255};
	mesh.gltf_texture_ids[0] = uploadGltfTexture(mesh.gltf_material.base_color_image, white, true);
	mesh.gltf_texture_ids[1] = uploadGltfTexture(mesh.gltf_material.normal_image, flat_normal, false);
	mesh.gltf_texture_ids[2] = uploadGltfTexture(mesh.gltf_material.metallic_roughness_image, white, false);
	mesh.gltf_texture_ids[3] = uploadGltfTexture(mesh.gltf_material.occlusion_image, white, false);
}

static unsigned int buildEnvironmentFiltered(unsigned int environment_texture, bool specular) {
	Program program;
	const std::string shader = specular ? "../shader/specular_prefilter_fragment.glsl" : "../shader/irradiance_fragment.glsl";
	if (!program.init("../shader/background_vertex.glsl", shader, "outColor")) {
		program.free();
		return 0;
	}
	GLint viewport[4], previous_program, previous_vao, previous_draw_fbo, previous_read_fbo;
	GLint previous_active_texture, previous_texture;
	GLboolean color_mask[4];
	glGetIntegerv(GL_VIEWPORT, viewport);
	glGetIntegerv(GL_CURRENT_PROGRAM, &previous_program);
	glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previous_vao);
	glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previous_draw_fbo);
	glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previous_read_fbo);
	glGetIntegerv(GL_ACTIVE_TEXTURE, &previous_active_texture);
	glGetBooleanv(GL_COLOR_WRITEMASK, color_mask);
	GLboolean depth = glIsEnabled(GL_DEPTH_TEST);
	GLboolean blend = glIsEnabled(GL_BLEND);
	GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
	GLboolean cull = glIsEnabled(GL_CULL_FACE);
	GLboolean srgb = glIsEnabled(GL_FRAMEBUFFER_SRGB);
	GLboolean discard = glIsEnabled(GL_RASTERIZER_DISCARD);
	glActiveTexture(specular ? GL_TEXTURE6 : GL_TEXTURE5);
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous_texture);
	GLuint texture = 0, framebuffer = 0, vao = 0;
	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, specular ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	const int width = specular ? 512 : 256;
	const int height = specular ? 256 : 128;
	const int levels = specular ? 6 : 1;
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, levels - 1);
	for (int level = 0; level < levels; ++level) {
		glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA16F, width >> level, height >> level, 0, GL_RGBA, GL_FLOAT, nullptr);
	}
	glGenFramebuffers(1, &framebuffer);
	glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
	bool complete = true;
	{
		glGenVertexArrays(1, &vao);
		glBindVertexArray(vao);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_BLEND);
		glDisable(GL_SCISSOR_TEST);
		glDisable(GL_CULL_FACE);
		glDisable(GL_FRAMEBUFFER_SRGB);
		glDisable(GL_RASTERIZER_DISCARD);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		program.bind();
		glUniform1i(program.uniform("environment_map"), 4);
		glActiveTexture(GL_TEXTURE4);
		glBindTexture(GL_TEXTURE_2D, environment_texture);
		for (int level = 0; level < levels; ++level) {
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, level);
			if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
				complete = false;
				break;
			}
			glViewport(0, 0, width >> level, height >> level);
			if (specular) glUniform1f(program.uniform("filter_roughness"), float(level) / float(levels - 1));
			glDrawArrays(GL_TRIANGLES, 0, 3);
		}
	}
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, previous_draw_fbo);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, previous_read_fbo);
	glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
	glBindVertexArray(previous_vao);
	glUseProgram(previous_program);
	glColorMask(color_mask[0], color_mask[1], color_mask[2], color_mask[3]);
	if (depth) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
	if (blend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
	if (scissor) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
	if (cull) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
	if (srgb) glEnable(GL_FRAMEBUFFER_SRGB); else glDisable(GL_FRAMEBUFFER_SRGB);
	if (discard) glEnable(GL_RASTERIZER_DISCARD); else glDisable(GL_RASTERIZER_DISCARD);
	glActiveTexture(specular ? GL_TEXTURE6 : GL_TEXTURE5);
	glBindTexture(GL_TEXTURE_2D, previous_texture);
	glActiveTexture(previous_active_texture);
	if (vao) glDeleteVertexArrays(1, &vao);
	glDeleteFramebuffers(1, &framebuffer);
	program.free();
	if (!complete) {
		glDeleteTextures(1, &texture);
		std::cerr << "Failed to create environment " << (specular ? "specular" : "irradiance") << " map" << std::endl;
		return 0;
	}
	return texture;
}

Editor::Editor(Eigen::Vector3f cam_init_pos, std::vector<std::string> obj_list, std::vector<std::string> tex_list) {
	mesh_upload_in_progress.store(false);
	mesh_upload_cancel_requested.store(false);
	mesh_upload_progress.store(0.0f);
	mesh_upload_stage.store(0);
	environment_texture = 0;
	environment_irradiance_texture = 0;
	environment_specular_texture = 0;
	background_vao = 0;
	environment_enabled = false;
	cursor = new Cursor();
	resources = new ResourceManager();
	cam = new Camera(cam_init_pos);
	model = Eigen::Matrix4f::Identity();
	cam->view(0,0) = 400.0/600.0 * cam->view(1,1);
	cur_mesh = 0;
	cur_tex = 0;
	render_mode = 1;
	useTex = 0;
	light_pos = cam_init_pos(0) * Vector3f(
		cos(cam_init_pos(1)) * cos(cam_init_pos(2)),
		sin(cam_init_pos(2)),
		sin(cam_init_pos(1)) * cos(cam_init_pos(2)));

	window = glfwCreateWindow(600, 400, "3D Viewer", nullptr, nullptr);    // Create a GLFWwindow object
	glfwMakeContextCurrent(window);
	glfwSetWindowSizeLimits(window, 600, 400, GLFW_DONT_CARE, GLFW_DONT_CARE);

	gui.nanogui_init(window, obj_list, tex_list, &useTex);
}

Editor::~Editor() {
	cancel_mesh_upload();
	if (mesh_upload_thread.joinable()) {
		mesh_upload_thread.join();
	}
	if (environment_irradiance_texture) glDeleteTextures(1, &environment_irradiance_texture);
	if (environment_specular_texture) glDeleteTextures(1, &environment_specular_texture);
	for (Mesh &mesh : mesh_vector) {
		glDeleteTextures(4, mesh.gltf_texture_ids);
	}
}

void Editor::start_mesh_upload(std::string filename, float scale) {
	if (mesh_upload_in_progress.load()) {
		return;
	}

	mesh_upload_cancel_requested.store(false);
	mesh_upload_progress.store(0.0f);
	mesh_upload_stage.store(1);
	mesh_upload_in_progress.store(true);
	pending_uploaded_mesh_name = filename.substr(filename.find_last_of("/") + 1, filename.length());
	gui.setUploadActive(true);
	gui.setUploadStage("processing model");

	if (mesh_upload_thread.joinable()) {
		mesh_upload_thread.join();
	}

	mesh_upload_thread = std::thread([this, filename, scale]() {
		std::unique_ptr<Mesh> loaded_mesh(new Mesh(filename, scale, &mesh_upload_progress, &mesh_upload_cancel_requested, &mesh_upload_stage));
		if (!mesh_upload_cancel_requested.load() && !loaded_mesh->load_cancelled) {
			std::lock_guard<std::mutex> lock(mesh_upload_mutex);
			pending_uploaded_mesh = std::move(loaded_mesh);
		}
		mesh_upload_stage.store(0);
		mesh_upload_in_progress.store(false);
	});
}

void Editor::cancel_mesh_upload() {
	if (!mesh_upload_in_progress.load()) {
		return;
	}
	mesh_upload_cancel_requested.store(true);
}

void Editor::poll_mesh_upload() {
	if (mesh_upload_in_progress.load()) {
		int stage = mesh_upload_stage.load();
		if (stage == 2) {
			gui.setUploadStage("creating VT mapping");
		} else {
			gui.setUploadStage("processing model");
		}
		gui.setUploadProgress(mesh_upload_progress.load());
		return;
	}

	if (mesh_upload_thread.joinable()) {
		mesh_upload_thread.join();
	}

	gui.setUploadActive(false);
	gui.setUploadProgress(0.0f);

	std::unique_ptr<Mesh> completed_mesh;
	{
		std::lock_guard<std::mutex> lock(mesh_upload_mutex);
		if (pending_uploaded_mesh != nullptr) {
			completed_mesh = std::move(pending_uploaded_mesh);
		}
	}

	if (completed_mesh == nullptr) {
		return;
	}

	float m1 = std::max(completed_mesh->top_right(0) - completed_mesh->bottom_left(0), completed_mesh->top_right(1) - completed_mesh->bottom_left(1));
	float m2 = std::max(m1, completed_mesh->top_right(2) - completed_mesh->bottom_left(2));
	completed_mesh->V = completed_mesh->V * 1.0/m2;

	int n = (int)mesh_vector.size();
	resources->addVAO(new VertexArrayObject());
	resources->addVBO(new VertexBufferObject());
	resources->addVBO(new VertexBufferObject());
	resources->addVBO(new VertexBufferObject());
	resources->addVBO(new VertexBufferObject());
	resources->addVBO(new VertexBufferObject());
	resources->addVBO(new VertexBufferObject());
	resources->addEBO(new ElementBufferObject());

	resources->_usedVAOs[n]->bind();
	resources->_usedVBOs[n*6]->update(completed_mesh->V.transpose());
	resources->_usedVBOs[n*6+1]->update(completed_mesh->VN.transpose());
	resources->_usedVBOs[n*6+2]->update(completed_mesh->TC.transpose());
	resources->_usedVBOs[n*6+3]->update(completed_mesh->N.transpose());
	resources->_usedVBOs[n*6+4]->update(completed_mesh->T.transpose());
	resources->_usedVBOs[n*6+5]->update(completed_mesh->AO.transpose());
	resources->_usedEBOs[n]->update(completed_mesh->Indices.transpose());

	uploadGltfMaterial(*completed_mesh);
	mesh_vector.push_back(*completed_mesh);

	gui.ml->names.push_back(pending_uploaded_mesh_name);
	gui.ml->toolbox->setLayout(new nanogui::GridLayout(nanogui::Orientation::Horizontal, 1,nanogui::Alignment::Maximum, 0, 0));
	gui.ml->addItem(pending_uploaded_mesh_name, (int)gui.ml->names.size() - 1);
	gui.screen->performLayout();
}

void Editor::insert_mesh(std::string filename, float scale) {
	printf("%s\n", filename.c_str());
	Mesh new_mesh(filename, scale);
	if (new_mesh.load_cancelled) {
		return;
	}

	float m1 = std::max(new_mesh.top_right(0) - new_mesh.bottom_left(0), new_mesh.top_right(1) - new_mesh.bottom_left(1));
	float m2 = std::max(m1, new_mesh.top_right(2) - new_mesh.bottom_left(2));
	new_mesh.V = new_mesh.V * 1.0/m2;

	int n = (int)mesh_vector.size();

	resources->addVAO(new VertexArrayObject());
	resources->addVBO(new VertexBufferObject());//v
	resources->addVBO(new VertexBufferObject());//n
	resources->addVBO(new VertexBufferObject());//tc
	resources->addVBO(new VertexBufferObject());//fn
	resources->addVBO(new VertexBufferObject());//tngt
	resources->addVBO(new VertexBufferObject());//ao

	resources->addEBO(new ElementBufferObject());//ebo

	resources->_usedVAOs[n]->bind();
	resources->_usedVBOs[n*6]->update(new_mesh.V.transpose());
	resources->_usedVBOs[n*6+1]->update(new_mesh.VN.transpose());
	resources->_usedVBOs[n*6+2]->update(new_mesh.TC.transpose());
	resources->_usedVBOs[n*6+3]->update(new_mesh.N.transpose());
	resources->_usedVBOs[n*6+4]->update(new_mesh.T.transpose());
	resources->_usedVBOs[n*6+5]->update(new_mesh.AO.transpose());
	resources->_usedEBOs[n]->update(new_mesh.Indices.transpose());

	uploadGltfMaterial(new_mesh);
	mesh_vector.push_back(new_mesh);
}

void Editor::delete_mesh(int index) {
	if ((int)mesh_vector.size() <= 1) {
		return;
	}

	if (index < 0 || index >= (int)mesh_vector.size()) {
		return;
	}

	glDeleteTextures(4, mesh_vector[index].gltf_texture_ids);
	mesh_vector.erase(mesh_vector.begin() + index);

	VertexArrayObject *vao = resources->_usedVAOs[index];
	vao->free();
	delete vao;
	resources->_usedVAOs.erase(resources->_usedVAOs.begin() + index);

	int vbo_start = index * 6;
	for (int k = 0; k < 6; ++k) {
		VertexBufferObject *vbo = resources->_usedVBOs[vbo_start];
		vbo->free();
		delete vbo;
		resources->_usedVBOs.erase(resources->_usedVBOs.begin() + vbo_start);
	}

	ElementBufferObject *ebo = resources->_usedEBOs[index];
	ebo->free();
	delete ebo;
	resources->_usedEBOs.erase(resources->_usedEBOs.begin() + index);

	gui.ml->removeItem(index);

	cur_mesh = std::max(0, std::min(gui.ml->selectedIndex, (int)mesh_vector.size() - 1));
	gui.ml->selectedIndex = cur_mesh;
	resources->loadMeshes(cur_mesh);
}

void Editor::delete_tex(int index) {
	if ((int)gui.ml2->names.size() <= 1) {
		return;
	}

	if (index < 0 || index >= (int)gui.ml2->names.size()) {
		return;
	}

	int tex_start = index * 4;
	for (int k = 0; k < 4; ++k) {
		Texture *tex = resources->_usedTextures[tex_start];
		glDeleteTextures(1, &tex->textureId1);
		delete tex;
		resources->_usedTextures.erase(resources->_usedTextures.begin() + tex_start);
	}

	gui.ml2->removeItem(index);
	cur_tex = std::max(0, std::min(gui.ml2->selectedIndex, (int)gui.ml2->names.size() - 1));
	gui.ml2->selectedIndex = cur_tex;
	if (useTex) {
		resources->loadTex(cur_tex);
	}
}

void Editor::add_tex(std::string foldername) {
	int num_textures = (int)(resources->_usedTextures.size());
	// int tex_num_use = 
	resources->addTexture(new Texture());
    // resources->activeTexture(num_textures + 0);
    resources->_usedTextures[num_textures + 0]->bind();
    resources->_usedTextures[num_textures + 0]->update(foldername + "diffuse.png");
    // resources->_usedTextures[num_textures + 0]->bind();
    // glActiveTexture(GL_TEXTURE0 + 1);
    
    resources->addTexture(new Texture());
    // resources->activeTexture(num_textures + 1);
    resources->_usedTextures[num_textures + 1]->bind();
    resources->_usedTextures[num_textures + 1]->update(foldername + "normal.png");
    // resources->_usedTextures[num_textures + 1]->bind();
    // glActiveTexture(GL_TEXTURE0 + 2);
    
    resources->addTexture(new Texture());
    // resources->activeTexture(num_textures + 2);
    resources->_usedTextures[num_textures + 2]->bind();
    resources->_usedTextures[num_textures + 2]->update(foldername + "glossiness.png");
    // resources->_usedTextures[num_textures + 2]->bind();
    // glActiveTexture(GL_TEXTURE0 + 3);

    resources->addTexture(new Texture());
    // resources->activeTexture(num_textures + 3);
    resources->_usedTextures[num_textures + 3]->bind();
    resources->_usedTextures[num_textures + 3]->update(foldername + "specular.png");
    // resources->_usedTextures[num_textures + 3]->bind();

    // resources->addTexture(new Texture());
    // // resources->activeTexture(num_textures + 4);
    // resources->_usedTextures[num_textures + 4]->bind();
    // resources->_usedTextures[num_textures + 4]->update(foldername + "specular.png");
    // // resources->_usedTextures[num_textures + 4]->bind();

}

void Editor::delete_environment_map(int index) {
	if (index < 0 || index >= (int)environment_map_paths.size()) {
		return;
	}

	environment_map_paths.erase(environment_map_paths.begin() + index);
	gui.environment_maps->removeItem(index);
	if (gui.environment_maps->items.empty()) {
		environment_enabled = false;
	}
	gui.screen->performLayout();
}

bool Editor::setEnvironmentMap(const std::string &path) {
	try {
		Imf::RgbaInputFile file(path.c_str());
		const Imath::Box2i data_window = file.dataWindow();
		const int width = data_window.max.x - data_window.min.x + 1;
		const int height = data_window.max.y - data_window.min.y + 1;
		Imf::Array2D<Imf::Rgba> pixels;
		pixels.resizeErase(height, width);
		file.setFrameBuffer(&pixels[0][0] - data_window.min.x - data_window.min.y * width, 1, width);
		file.readPixels(data_window.min.y, data_window.max.y);
		for (int row = 0; row < height; ++row) {
			for (int column = 0; column < width; ++column) {
				Imf::Rgba &pixel = pixels[row][column];
				if (!pixel.r.isFinite()) pixel.r.setBits(0);
				if (!pixel.g.isFinite()) pixel.g.setBits(0);
				if (!pixel.b.isFinite()) pixel.b.setBits(0);
			}
		}

		if (environment_texture == 0) {
			glGenTextures(1, &environment_texture);
		}
		glActiveTexture(GL_TEXTURE4);
		glBindTexture(GL_TEXTURE_2D, environment_texture);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_HALF_FLOAT, &pixels[0][0]);
		glGenerateMipmap(GL_TEXTURE_2D);
		unsigned int irradiance_texture = buildEnvironmentFiltered(environment_texture, false);
		unsigned int specular_texture = buildEnvironmentFiltered(environment_texture, true);
		if (environment_irradiance_texture) glDeleteTextures(1, &environment_irradiance_texture);
		if (environment_specular_texture) glDeleteTextures(1, &environment_specular_texture);
		environment_irradiance_texture = irradiance_texture;
		environment_specular_texture = specular_texture;
		glActiveTexture(GL_TEXTURE0);
		environment_enabled = true;
		return true;
	} catch (const std::exception &error) {
		std::cerr << "Failed to load environment map " << path << ": " << error.what() << std::endl;
		return false;
	}
}

void Editor::setGUICallbacks() {
	gui.setLightPosition(light_pos);
	gui.light_submenu->setCallback([this]() {
		environment_enabled = false;
	});
	gui.environment_maps->setCallback([this]() {
		const int index = gui.environment_maps->selectedIndex;
		if (environment_texture != 0) {
			environment_enabled = true;
		} else if (index >= 0 && index < (int)environment_map_paths.size()) {
			setEnvironmentMap(environment_map_paths[index]);
		}
	});
	gui.environment_maps->open_mesh->setCallback([this]() {
		std::string pathname = nanogui::file_dialog({{"exr", "OpenEXR Image"}}, false);
		if (pathname.empty() || !setEnvironmentMap(pathname)) return;

		std::string filename = pathname.substr(pathname.find_last_of("/\\") + 1);
		gui.environment_maps->addItem(filename, (int)gui.environment_maps->names.size());
		gui.environment_maps->names.push_back(filename);
		environment_map_paths.push_back(pathname);
		gui.environment_maps->setSelectedIndex((int)gui.environment_maps->names.size() - 1, true);
		gui.screen->performLayout();
	});
	gui.environment_maps->setSelectCallback([this](int index) {
		if (index < 0 || index >= (int)environment_map_paths.size()) {
			environment_enabled = false;
			return;
		}
		setEnvironmentMap(environment_map_paths[index]);
	});
	gui.environment_maps->setDeleteCallback([this](int index) {
		delete_environment_map(index);
	});
	environment_map_paths = {
		"../environment/qwantani_dusk_2_2k.exr",
		"../environment/ferndale_studio_12_2k.exr",
		"../environment/old_bus_depot_4k.exr",
		"../environment/aarfontein_sunrise_2k.exr"
	};
	if (!setEnvironmentMap(environment_map_paths[0])) {
		environment_enabled = false;
	}

	gui.render_mode->setCallback([this](int a) {
		this->gui.render_mode->setSelectedIndex(a);
		nanogui::Button * buttonA = ((nanogui::Button *)gui.render_mode->popup()->children()[a]);
		buttonA->mouseEnterEvent({0,0}, false);
		this->render_mode = a;

		//std::cout << this->gui.render_mode->items().size() << std::endl;
		if (a == 0) {
			this->gui.diffuse_color->lab->setCaption("Diffuse");
			this->gui.specular_color->setVisible(true);
			this->gui.roughness->setVisible(false);
			this->gui.glossiness->setVisible(false);
			this->gui.metallic->setVisible(false);
			this->gui.pbr_ambient->setVisible(false);
			this->gui.shineness->setVisible(true);
			this->gui.ambient->setVisible(true);
			this->gui.screen->performLayout();
			// this->gui.shineness->setVisible(true);
			//this->gui.nanoguiWindow->setSize(gui.nanoguiWindow->size() - Eigen::Vector2i(0,20));
		} else if (a == 1) {
			this->gui.diffuse_color->lab->setCaption("Diffuse");
			this->gui.specular_color->setVisible(true);
			this->gui.roughness->setVisible(false);
			this->gui.glossiness->setVisible(true);
			this->gui.metallic->setVisible(false);
			this->gui.pbr_ambient->setVisible(true);
			this->gui.shineness->setVisible(false);
			this->gui.ambient->setVisible(false);
			this->gui.screen->performLayout();
			//this->gui.nanoguiWindow->setSize(gui.nanoguiWindow->size() + Eigen::Vector2i(0,20));
		} else {
			this->gui.diffuse_color->lab->setCaption("Base Color");
			this->gui.specular_color->setVisible(false);
			this->gui.roughness->setVisible(true);
			this->gui.glossiness->setVisible(false);
			this->gui.metallic->setVisible(true);
			this->gui.pbr_ambient->setVisible(true);
			this->gui.shineness->setVisible(false);
			this->gui.ambient->setVisible(false);
			this->gui.screen->performLayout();
		}
		// std::cout << this->gui.nanoguiWindow->size() << std::endl;
		// std::cout << this->gui.tb->size() << std::endl;
	});

	gui.texOrColor->setCallback([this](int a) {
		this->gui.texOrColor->setSelectedIndex(a);
		nanogui::Button * buttonA = ((nanogui::Button *)gui.texOrColor->popup()->children()[a]);
		buttonA->mouseEnterEvent({0,0}, false);
		// if (a==0) this->useTex = a;
		this->useTex = a;
		this->gui.ml2->setBackgroundColor(nanogui::Color(255, 255, 255, 255));

		int ml2_selectedIndex = this->gui.ml2->selectedIndex;
		this->gui.ml2->items[ml2_selectedIndex]->setBackgroundColor(nanogui::Color(255, 255, 255, 255));
        this->gui.ml2->items[ml2_selectedIndex]->setPushed(false);

        this->gui.ml2->setPushed(false);
	});
	gui.b1->setCallback([&]{cam->pause_or_resume();});
	gui.tb->setCallback([this](const int n) {
		this->resources->setFloat(0, "p", n);
	});
	nanogui::IntBox<int> * light_intensity_w = (nanogui::IntBox<int> *)gui.light_intensity->w;
	light_intensity_w->setCallback([this](const int n) {
		this->resources->setFloat(0, "light_intensity", n);
	});
	gui.light_position_x->setCallback([this](const float value) {
		this->light_pos.x() = value;
	});
	gui.light_position_y->setCallback([this](const float value) {
		this->light_pos.y() = value;
	});
	gui.light_position_z->setCallback([this](const float value) {
		this->light_pos.z() = value;
	});
	nanogui::IntBox<int> * gloss_w = (nanogui::IntBox<int> *)gui.glossiness->w;
	gloss_w->setCallback([this](const int n) {
		// std::cout << "hello" << std::endl;
		this->resources->setFloat(0, "kg", n);
	});
	nanogui::IntBox<int> * roughness_w = (nanogui::IntBox<int> *)gui.roughness->w;
	roughness_w->setCallback([this](const int n) {
		this->resources->setFloat(0, "roughness", n / 100.0f);
	});
	nanogui::IntBox<int> * metallic_w = (nanogui::IntBox<int> *)gui.metallic->w;
	metallic_w->setCallback([this](const int n) {
		this->resources->setFloat(0, "metallic", n / 100.0f);
	});
	auto tb_callback = [this](ColorController* cc, std::string s, int i, int n) {
		nanogui::Color c = cc->intbox_callback(i, n);
		this->resources->setFloat(0, s, c.r()*255.0, c.g()*255.0, c.b()*255.0);
	};
	auto cw_callback = [this](ColorController* cc, std::string s, const nanogui::Color &c) {
		cc->colorwheel_callback(c);
		this->resources->setFloat(0, s, c.r()*255.0, c.g()*255.0, c.b()*255.0);
	};
	auto open_mesh_callback = [&]() {
		std::string pathname = nanogui::file_dialog({
			{"obj", "Wavefront OBJ"},
			{"glb", "Binary glTF"},
			{"gltf", "glTF"}
		}, false);
		if (pathname.length() == 0) return;
		start_mesh_upload(pathname, 6);
	};
	auto open_tex_callback = [&]() {
		auto result = directory_dialog({{"", ""}}, false, true);
		std::string pathname = result.empty() ? "" : result.front();
		if (pathname.length() == 0) return;
		std::string file = pathname.substr(pathname.find_last_of("/") + 1, pathname.length());
		add_tex(pathname + "/");
		gui.ml2->toolbox->setLayout(new nanogui::GridLayout(nanogui::Orientation::Horizontal, 1,nanogui::Alignment::Maximum, 0, 0));
		gui.ml2->addItem(file ,(int)gui.ml2->names.size(), &useTex);
		gui.ml2->names.push_back(file);
		gui.screen->performLayout();
	};

	gui.cc->tb_r->setCallback([this, tb_callback](const int n) {tb_callback(gui.cc, "diffuse", 0, n);});
	gui.cc->tb_g->setCallback([this, tb_callback](const int n) {tb_callback(gui.cc, "diffuse", 1, n);});
	gui.cc->tb_b->setCallback([this, tb_callback](const int n) {tb_callback(gui.cc, "diffuse", 2, n);});
	gui.cc->cw->setCallback([this, cw_callback](const nanogui::Color &c) {cw_callback(gui.cc, "diffuse", c);});

	gui.cc2->tb_r->setCallback([this, tb_callback](const int n) {tb_callback(gui.cc2, "specular", 0, n);});
	gui.cc2->tb_g->setCallback([this, tb_callback](const int n) {tb_callback(gui.cc2, "specular", 1, n);});
	gui.cc2->tb_b->setCallback([this, tb_callback](const int n) {tb_callback(gui.cc2, "specular", 2, n);});
	gui.cc2->cw->setCallback([this, cw_callback](const nanogui::Color &c) {cw_callback(gui.cc2, "specular", c);});

	gui.cc3->tb_r->setCallback([this, tb_callback](const int n) {tb_callback(gui.cc3, "ambient", 0, n);});
	gui.cc3->tb_g->setCallback([this, tb_callback](const int n) {tb_callback(gui.cc3, "ambient", 1, n);});
	gui.cc3->tb_b->setCallback([this, tb_callback](const int n) {tb_callback(gui.cc3, "ambient", 2, n);});
	gui.cc3->cw->setCallback([this, cw_callback](const nanogui::Color &c) {cw_callback(gui.cc3, "ambient", c);});

	gui.cc4->tb_r->setCallback([this, tb_callback](const int n) {tb_callback(gui.cc4, "pbr_ambient", 0, n);});
	gui.cc4->tb_g->setCallback([this, tb_callback](const int n) {tb_callback(gui.cc4, "pbr_ambient", 1, n);});
	gui.cc4->tb_b->setCallback([this, tb_callback](const int n) {tb_callback(gui.cc4, "pbr_ambient", 2, n);});
	gui.cc4->cw->setCallback([this, cw_callback](const nanogui::Color &c) {cw_callback(gui.cc4, "pbr_ambient", c);});

	gui.ml->open_mesh->setCallback(open_mesh_callback);
	gui.ml->setDeleteCallback([this](int index) {
		delete_mesh(index);
	});
	gui.ml2->open_mesh->setCallback(open_tex_callback);
	gui.ml2->setDeleteCallback([this](int index) {
		delete_tex(index);
	});
	gui.cancel_upload->setCallback([this] {
		cancel_mesh_upload();
	});
}

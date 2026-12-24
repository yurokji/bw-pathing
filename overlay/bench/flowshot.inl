// Pictures of a run, as the game itself draws them (target flowshot, for the
// video): FLOWSHOT=<dir>. ground.bin: the whole map without the ordered units,
// atlas.bin: their frames in every player color, units.bin: per frame and unit
// position, body and shadow (top left, frame, flipped). check.bin: one whole
// map drawn by the engine, to compare a composed picture with.
struct FlowShot {
	std::unique_ptr<ui_functions> ui;
	FILE* out = nullptr;
	std::string dir;
	std::vector<unit_t*> us;
	std::vector<uint8_t> buf;
	const grp_t* body = nullptr;
	const grp_t* shade = nullptr;

	static void put(FILE* f, int v) {
		int16_t s = (int16_t)v;
		std::fwrite(&s, 2, 1, f);
	}
	void map_picture(const char* name, bool hide) {
		std::vector<sprite_t*> off;
		for (auto* u : us) {
			if (hide && u->sprite && !ui->s_hidden(u->sprite)) {
				u->sprite->flags |= sprite_t::flag_hidden;
				off.push_back(u->sprite);
			}
		}
		std::fill(buf.begin(), buf.end(), 0);
		ui->draw_tiles(buf.data(), ui->screen_width);
		ui->draw_sprites(buf.data(), ui->screen_width);
		for (auto* s : off) s->flags &= ~sprite_t::flag_hidden;
		FILE* f = std::fopen((dir + "/" + name).c_str(), "wb");
		int wh[2] = {(int)ui->screen_width, (int)ui->screen_height};
		std::fwrite(wh, 4, 2, f);
		std::fwrite(ui->tileset_img.wpe.data(), 1, 1024, f);
		std::fwrite(&ui->tileset_img.dark_pcx.data[256 * 18], 1, 256, f);
		std::fwrite(buf.data(), 1, buf.size(), f);
		std::fclose(f);
	}
	void start(state& st, const std::string& mpq, const char* d, std::vector<unit_t*> units) {
		dir = d;
		us = std::move(units);
		game_player p;
		p.set_st(st);
		ui = std::make_unique<ui_functions>(std::move(p));
		ui->create_window = false;
		auto files = std::make_shared<decltype(data_loading::data_files_directory(""))>(data_loading::data_files_directory(mpq.c_str()));
		ui->load_data_file = [files](a_vector<uint8_t>& data, a_string name) { (*files)(data, std::move(name)); };
		ui->init();
		ui->set_image_data();
		ui->screen_width = ui->view_width = st.game->map_width;
		ui->screen_height = ui->view_height = st.game->map_height;
		ui->view_scale = fp16::integer(1);
		ui->screen_pos = xy(0, 0);
		buf.resize(ui->screen_width * ui->screen_height);
		map_picture("ground.bin", true);
		out = std::fopen((dir + "/units.bin").c_str(), "wb");
	}
	void frame(int n, int check) {
		for (auto* u : us) {
			int v[8] = {u->sprite->position.x, u->sprite->position.y, 0, 0, -1, 0, 0, -1};
			for (auto* im : ptr(u->sprite->images)) {
				if (ui->i_flag(im, image_t::flag_hidden)) continue;
				const bool sh = im->modifier == 10;
				if (!sh && im->modifier > 1) continue;
				(sh ? shade : body) = im->grp;
				const xy at = ui->get_image_map_position(im);
				int* w = v + (sh ? 5 : 2);
				w[0] = at.x;
				w[1] = at.y;
				w[2] = (int)im->frame_index | (ui->i_flag(im, image_t::flag_horizontally_flipped) ? 0x4000 : 0);
			}
			for (int x : v) put(out, x);
		}
		if (n == check) map_picture("check.bin", false);
	}
	void finish() {
		if (!out) return;
		std::fclose(out);
		FILE* f = std::fopen((dir + "/atlas.bin").c_str(), "wb");
		for (const grp_t* g : {body, shade}) {
			put(f, g ? (int)g->frames.size() : 0);
			if (!g) continue;
			for (auto& fr : g->frames) {
				const size_t w = fr.size.x, h = fr.size.y;
				put(f, (int)w);
				put(f, (int)h);
				std::vector<uint8_t> px(w * h + 1);
				if (w && h) draw_frame(fr, false, px.data(), w, 0, 0, w, h);
				std::fwrite(px.data(), 1, w * h, f);
			}
		}
		for (auto& c : ui->img.player_unit_colors) std::fwrite(c.data(), 1, 8, f);
		std::fclose(f);
		ui.release();  // (ends with the process: the state it points at is the run's)
		out = nullptr;
	}
};

// Target for the experiment: OpenBW's own vision code on a hand-made map, drawn as text, with fog.
#include "bwgame.h"
#include <cstdio>
#include <cstring>
#include <memory>
using namespace bwgame;
struct view: game_load_functions {
  using game_load_functions::game_load_functions;
  int play_local_player=0; char scr[24][65];
  void draw(){
    int lit=0; for(auto&t:st.tiles) lit+=!(t.visible&1); std::printf("lit tiles %d, frame %d\n",lit,st.current_frame);
    for(int y=0;y<24;y++){ for(int x=0;x<64;x++) scr[y][x]=(tile_visibility({x*32,y*32})&(1<<play_local_player))?' ':'#'; scr[y][64]=0; }
    for(size_t y=0;y!=game_st.map_tile_height;++y)
      for(auto* sprite: ptr(st.sprites_on_tile_line.at(y))){
        if(s_hidden(sprite)) continue;
        if(!(sprite->visibility_flags&(1<<play_local_player))) continue;     // the fog rule from the design
        scr[sprite->position.y/32][sprite->position.x/32]=sprite->owner==play_local_player?'M':'D';
      }
    for(auto&r:scr) std::puts(r);
    std::puts("--"); std::fflush(stdout);
  }
};
int main(){
  auto g=std::make_unique<global_state>(); auto gs=std::make_unique<game_state>(); auto st=std::make_unique<state>();
  st->global=g.get(); st->game=gs.get();
  gs->map_tile_width=64; gs->map_tile_height=24; gs->map_width=64*32; gs->map_height=24*32;
  gs->gfx_tiles.resize(64*24); gs->cv5.resize(1); gs->vf4.resize(1);
  view v(*st); v.generate_sight_values();
  st->tiles.resize(64*24); for(auto&t:st->tiles){t.visible=0xff;t.explored=0xff;t.flags=0;}
  st->sprites_on_tile_line.resize(24);
  std::vector<std::unique_ptr<sprite_t>> sp; std::vector<std::unique_ptr<thingy_t>> th;
  auto add=[&](int owner,int x,int y){ sp.emplace_back(new sprite_t{}); auto*s=sp.back().get(); s->index=sp.size(); s->owner=owner; s->position={x*32+16,y*32+16};
    v.add_sprite_to_tile_line(s); th.emplace_back(new thingy_t{}); th.back()->sprite=s; };
  add(0,6,12); add(0,8,12); add(1,44,9);
  int gx=6,gy=12,cd=1; char cmd[32];
  while(std::scanf("%31s",cmd)==1){
    if(!std::strcmp(cmd,"go")){ if(std::scanf("%d%d",&gx,&gy)!=2) break; }
    else if(!std::strcmp(cmd,"run")){ int n; if(std::scanf("%d",&n)!=1) break;
      while(n--){
        if(--cd==0){cd=100; for(auto&t:st->tiles) t.visible=0xff;}
        for(int i=0;i<2;i++){ auto*s=sp[i].get(); xy p=s->position, q{(gx+i*2)*32+16,gy*32+16};
          p.x+=std::max(-5,std::min(5,q.x-p.x)); p.y+=std::max(-5,std::min(5,q.y-p.y)); v.move_sprite(s,p); v.reveal_sight_at(p,8,1,false); }
        for(auto&t:th) v.update_thingy_visibility(t.get(),{32,32});
        ++st->current_frame; } }
    else if(!std::strcmp(cmd,"look")) v.draw();
    else if(!std::strcmp(cmd,"speed")){ int n; if(std::scanf("%d",&n)!=1) break; std::printf("speed %d\n",n); }
  }
}

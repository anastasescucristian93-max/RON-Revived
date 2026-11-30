/* Shared between the modules of the DLL. */
#pragma once
#include <windows.h>

extern UINT_PTR g_delta; /* actual exe base - preferred base (ASLR) */
#define VA(a) ((UINT_PTR)(a) + g_delta)

extern char g_dir[MAX_PATH]; /* DLL folder (= game folder), with trailing backslash */

void logf_(const char *fmt, ...);
float ini_float(const char *path, const char *section, const char *key, float def);

/* lang.c (ten languages; the DLL's texts in the chosen one) */
void lang_load_config(const char *ini_path);
void lang_install(void);
const char *lang_text(const char *en);       /* UTF-8 translation of an English text, or the text */
void lang_string(void *str, const char *utf8); /* a game String from UTF-8 text */
int lang_count(void);                        /* 10, or the game's 5 with more_languages=0 */
const wchar_t *lang_name(int i);             /* i in the game's order: DE EN ES FR IT RU PT PL TR RO */
const wchar_t *lang_short(int i);            /* the prefs code, "DE" ... */
const char *lang_steam(int i);               /* Steam's name, "german" ... */

/* fog.c */
void fog_load_config(const char *ini_path);
void fog_init(void);
extern int g_fog_enabled;
void hk_fill_fog_texcoords(void);
void hk_invalidate_fog_cache(void);
extern void *g_orig_fill_fog_texcoords;
extern void *g_orig_invalidate_fog_cache;

/* nation_art.c */
extern int g_nation_art_enabled;
extern void *g_orig_draw_build;
void nation_art_load_config(const char *dir);
void hk_draw_build(void);

/* build_grid.c */
extern int g_grid_enabled;
extern void *g_orig_draw_template;
void grid_load_config(const char *ini_path);
void hk_draw_template(void);
/* ghost buildings while one is placed (build_grid.c), around nation_art.c's draw_build hook */
extern int g_ghost_enabled;
typedef struct { char *chad, *rdata; void *rmap; unsigned char alpha; int on; } ghost_t;
void ghost_begin(ghost_t *g, void *pieces, char *chad, char *rdata);
void ghost_end(const ghost_t *g);

/* subpixel.c */
extern int g_subpixel_enabled;
extern int g_dist_patch_applied;
void subpixel_load_config(const char *ini_path);
void subpixel_begin(const char *chad, const char *rdata);
void subpixel_end(void);
void subpixel_apply(float *verts, int n);

/* ron_camera.c: hooks shared by several features */
extern int g_hook_draw_build;   /* nation art || subpixel */
extern int g_hook_init_display; /* ui scale || subpixel || postfx (d3dgl hooks) */

/* ui_scale.c */
extern int g_ui_scale_enabled;
extern void *g_orig_init_display_quick;
extern void *g_orig_iface_uvs;
void ui_scale_load_config(const char *ini_path);
void hk_init_display_quick(void);
void hk_ui_iface_uvs(void);
float ui_scale_now(void);

/* qol.c */
extern int g_qol_enabled;
extern int g_show_hp;
extern int g_group_selection;
void qol_load_config(const char *ini_path);
void qol_create_buttons(void *iface);
int qol_button_clicked(void *button);
void qol_tick(double now);

void qol_install(void);
int qol_military_row(const void *build_type);
int qol_button_redraw(void *button);
void *qol_iface_tex(const char *name); /* an IFACETEX of interface.xml's IFACEMAINBASE block */

/* panel.c */
extern int g_panel_enabled;
void panel_load_config(const char *ini_path);
void panel_install(void);

/* override.c */
extern int g_override_enabled;
void override_load_config(const char *ini_path);
void override_install(void);
void override_redirect(const char *rel, const char *path);
void *hook_export(HMODULE mod, const char *name, void *repl);

/* launcher.c (patriots.exe, the launcher started before the game) */
#define LAUNCHER_TIMESTAMP 0x597669EDu
void launcher_install(void);
void *launcher_patch_import(HMODULE module, const char *func, void *repl);
DWORD *launcher_load_bgra(const char *name, int straight, int *w, int *h); /* launcher_res\<name> */
int launcher_picture_rect(RECT *r); /* the picture's panel in the background window */
/* launcher_lang.c (the launcher's language button) */
void launcher_lang_install(const char *res_dir, int scale_percent, const WCHAR *font);
void launcher_lang_attach(HWND dlg); /* the controls' dialog, once laid out */
void launcher_sound(int which);      /* launcher.c: 0 = the mouse came onto a button, 1 = pressed */
void launcher_text(const char *key, const WCHAR *def, WCHAR *out, int size); /* in the chosen language */
/* launcher_update.c (the Update plate when a new version is out) */
void launcher_update_install(const char *res_dir, int scale_percent, const WCHAR *font);
void launcher_update_attach(HWND dlg);
void launcher_update_relabel(void); /* the language changed */
int launcher_http_get(const char *url, char *out, int size); /* `url` into `out`; the bytes read, or -1 */
/* launcher_extras.c: `url` into `path`, SHA-256 checked; progress in *done_kb, stopped by *cancel */
int launcher_download(const char *url, const WCHAR *path, const char *sha, volatile LONG *done_kb,
                      volatile LONG *cancel);
/* the list of the latest release, for the updater and the extras (package/build_package.py) */
#define RON_REVIVED_INDEX "https://github.com/anastasescucristian93-max/RON-Revived/releases/latest/download/RON_Revived_update.txt"
/* launcher_extras.c (the Extras tray: optional downloads) */
void launcher_extras_install(const char *res_dir, int scale_percent, const WCHAR *font);
void launcher_extras_attach(HWND dlg);
void launcher_extras_relabel(void);

/* kills.c */
extern int g_kills_enabled;
void kills_load_config(const char *ini_path);
void kills_install(void);
extern int g_sel_kills_row; /* selpanel.c keeps the group grid's top row for the kills */
void kills_draw_count(char *panel, int kills, int right, int y, int h); /* skull + number, ending at right */
/* unitcards.c (several selected: the Unit cards button, one card per unit or grouped by kind) */
void unitcards_load_config(const char *ini_path);
void unitcards_install(void);
int unitcards_wanted(void);
void unitcards_draw(char *panel, const short *rect); /* from kills.c's draw_group_name wrapper */
void unitcards_tick(void);
/* armycam.c (a double press of Cycle Military selects the army without moving the camera) */
extern int g_armycam_enabled;
extern void *g_orig_cycle_military;
void hk_cycle_military(void);
void armycam_load_config(const char *ini_path);
void armycam_install(void);
void armycam_tick(void);
/* siloqueue.c (a Missile Silo holds several missiles; a rule of the simulation) */
extern int g_silo_enabled;
extern void *g_orig_silo_finished;
void hk_silo_finished(void);
int siloqueue_open(const char *obj); /* a human player's silo: no queue limit (nukefx.c's button) */
void siloqueue_load_config(const char *ini_path);
void siloqueue_install(void);
/* silolaunch.c (several selected silos fire one missile per click, in turn; interface only) */
void silolaunch_load_config(const char *ini_path);
void silolaunch_install(void);
int silolaunch_wanted(void);
void silolaunch_before_pick(void);         /* placement.c's Options::picked_spot hook */
void silolaunch_after_pick(void *options);
/* hud.c */
void hud_load_config(const char *ini_path);
void hud_install(void);
float hud_text_scale(void); /* the numbers' enlargement, inside the panel's and counters' drawing */
int hud_number(int value, int x, int y, int h, unsigned color, int draw); /* real-font digits; width, 0 = none */
/* respanel.c (the resource panel's worker bars, market on the right) */
void respanel_load_config(const char *ini_path);
void respanel_install(void);
/* flags.c */
extern int g_flags_enabled;
void flags_load_config(const char *ini_path);
void flags_install(void);
void *flags_tex(int tribe);
void *flags_choice_tex(int id);
int flags_nation_combo(char *combo);
void flags_draw(void *tex, const short *rect, unsigned color);
void flags_draw_bg(const short *rect, unsigned color);
/* nation_grid.c */
extern int g_ngrid_enabled;
void ngrid_load_config(const char *ini_path);
void ngrid_install(void);
/* ai_names.c */
extern int g_ai_names_enabled;
extern int g_reveal_ai;
void ai_names_load_config(const char *ini_path);
void ai_names_install(void);
/* assistant.c */
extern int g_assist_enabled;
void assistant_load_config(const char *ini_path);
void assistant_install(void);
int assistant_kinds(void);
const char *assistant_kind_label(int k);
int assistant_allowed(int k);
void assistant_set_allowed(int k, int on);
int assistant_reserve(void);
void assistant_set_reserve(int v);
/* assist_orders.c */
void assist_orders_load_config(const char *ini_path);
void assist_orders_install(void);
/* assist_panel.c */
void assist_panel_create(char *iface, char *parent);
void assist_panel_toggle(char *parent);
int assist_panel_is(void *btn);
void assist_panel_click(void);
void assist_panel_install(void); /* the number keys stay your control groups while the computer plays */
int assist_panel_redraw(void *btn);
/* armageddon.c */
extern int g_arm_enabled;
void armageddon_load_config(const char *ini_path);
void armageddon_install(void);

/* corpses.c (dead units and wrecks last longer; simulation) */
void corpses_load_config(const char *ini_path);
void corpses_install(void);
/* animfix.c (zero-length animations no longer freeze the game) */
void animfix_install(void);
extern int g_zoom_trace, g_debug_viewports; /* [debug] in ron_camera.ini */
int arm_type_blocked(int type);
/* nonukes.c (the Nukes slider of the game setup: None, a count, Unlimited) */
extern int g_nonukes_enabled;
void nonukes_load_config(const char *ini_path);
void nonukes_install(void);
int nonukes_type_blocked(int type); /* datacenter.c's type_eligible hook: 0 = not offered */
int nonukes_launch_full(void);       /* armageddon.c's can_nuke: the chosen count is used up */
void nonukes_frame(void);            /* airdrop.c's Objects::process_all: the Armageddon constants */
/* unitbans.c (the game setup's Units window; rides on nonukes.c's setup screen hooks) */
extern int g_unitbans_enabled;
void unitbans_load_config(const char *ini_path);
void unitbans_install(void);              /* from nonukes_install */
int unitbans_type_blocked(int type);      /* datacenter.c's type_eligible hook: 0 = not offered */
void unitbans_frame(void);                /* from nonukes_frame */
void unitbans_setup(char *sw);            /* from nonukes.c's setup_checks hook */
int unitbans_check_redraw(char *sw, char *box, int id); /* from nonukes.c's on_check_redraw hook */
void unitbans_setup_game(char *sw);       /* from nonukes.c's setup_game hook */
int nukefx_nukes_in_flight(void);    /* nukefx.c: Nuclear Missiles and ICBMs in the air now */
/* nukefx.c (a nuclear blast's white flash fades with its distance from the screen centre) */
void nukefx_load_config(const char *ini_path);
void nukefx_install(void);
extern int g_nuke_sim_enabled;
void nukefx_frame(void);
void nukefx_make_options(char *b);
int nukefx_is_option(int code, int type);
int nukefx_charges(void);
int nukefx_reach_ring(int type);
int nukefx_drops_offer(int type);
/* editorfix.c (saving over a scenario no longer crashes the Workshop window) */
extern int g_editorfix_on;
extern void *g_orig_pub_existing;
void hk_pub_existing(void);
/* editorplay.c (a PLAY button at the top of the scenario editor: Test Scenario, STOP, the time) */
void editorplay_load_config(const char *ini_path);
int editorplay_wanted(void);
void editorplay_install(void);
void editorplay_draw(void); /* from rankfx.c's map window redraw */
void qol_hide_buttons(void); /* qol.c: hides the round buttons (the editor's test ended) */
/* citybuild.c (a tool: places city_plan.txt in the scenario editor, [debug] city_builder) */
void citybuild_load_config(const char *ini_path);
int citybuild_wanted(void);
void citybuild_run(void);
/* remote.c (development: drive the game in the background, [debug] remote_control) */
void remote_load_config(const char *ini_path);
void remote_install(void);
int remote_play_pressed(void); /* once after a "playbutton" command */
/* cluster.c (the Cluster Missile opens over its target and drops bomblets) */
void cluster_load_config(const char *ini_path);
int cluster_wanted(void);
void cluster_frame(void);
void cluster_demo(int tx, int ty); /* remote.c's "clusterdemo [x y]", tiles */           /* from airdrop.c's Objects::process_all hook */
int cluster_drops_offer(int type);  /* assistant.c's make_me hook: the computer does not buy them */
void cluster_draw_ground(void);     /* from nukefx.c's Nuke::draw_underlays hook: the bomblets' scorch marks */
void cluster_each_target(void (*fn)(float x, float y, float r, float f, const int (*spots)[2], int n)); /* nukefx.c's signs */
float cluster_shake_amount(float (*weight)(float x, float y), float now_f); /* nukefx.c's camera shake */
int nukefx_scorch_frames(void);     /* nukefx.c: frames a scorch mark lasts (430 x scorch_percent / 100) */
void nukefx_small_scorch(float x, float y, int age, float radius_tiles); /* a nuke's scorch, smaller */
/* notices.c */
void notices_load_config(const char *ini_path);
void notices_install(void);
/* minimap.c (the minimap at the top right while the interface is folded, in three sizes) */
#define MINIMAP_BUTTON 30 /* the size button, interface units */
extern int g_minimap_timer_top; /* the game's clocks start at this y (45, or under the minimap) */
void minimap_load_config(const char *ini_path);
void minimap_install(void);
void minimap_tick(void);
int minimap_button_pos(int *x, int *y); /* screen, interface units; 0 = no button now */
void minimap_cycle_size(void);
int minimap_frame_wanted(void); /* the steel frame round the folded minimap is on */
void minimap_draw_frame(void);  /* from rankfx.c's Console::on_redraw, under the minimap */
/* selpanel.c (the full selection panel while the interface is folded, grouped by kind) */
void selpanel_load_config(const char *ini_path);
void selpanel_install(void);
/* survival.c */
void survival_load_config(const char *ini_path);
void survival_install(void);
/* menuhelp.c: the main menu's help line under the menu's frame, centred */
void menuhelp_load_config(const char *ini_path);
void menuhelp_install(void);
/* menufade.c: the main menu's background scenes cross-fade instead of dipping to black */
void menufade_load_config(const char *ini_path);
void menufade_install(void);
/* lobby_list.c: the Game Browser's game list on one line per game, a Host column, plain titles */
extern int g_lobby_list_enabled;
extern void *g_orig_lobby_row;
int __attribute__((thiscall)) hk_lobby_row(void *self, char *lb, const short *rect, void *entry);
void lobby_list_load_config(const char *ini_path);
void lobby_list_install(void);
void chatlog_load_config(const char *ini_path); /* chatlog.c: the chat box shows the match's chat */
void chatlog_install(void);
void chatlog_new_game(void); /* datacenter.c's Leaders::init hook: the history starts empty */
void lobbychat_load_config(const char *ini_path); /* lobbychat.c: the game setup's chat, larger and in colour */
void lobbychat_install(void);
void lobby_list_publish(void); /* unitbans.c's send_game hook, the host: the lobby key "rr_ver" */
/* window_title.c: the game window's title reads "Rise of Nations: Revived" ([ui] window_title) */
void wintitle_load_config(const char *ini_path);
void wintitle_install(void);
void survival_setup_game(void); /* nonukes.c's setup_game hook, after the game's */
int survival_combo_text(char *combo, void *str_out); /* flags.c: a Survival setup's fixed combo text */
int survival_list_text(char *combo, int item, void *str_out); /* flags.c: a row of its open lists */
void survival_setup_checks(char *sw); /* nonukes.c's setup_checks hook: the Survival setup's rows */
int survival_setup_active(void);       /* the setup the Survival button opened is up */
int survival_hidden_check(int id);     /* a check box (or the Nukes slider 14) it hides */
int survival_hero_choice(void);        /* the Survival hero: 0 infantry, 1 cavalry */
void survival_hero_toggle(void);       /* unitbans.c's button in the Survival setup */
int survival_button_redraw(char *sw, char *button); /* unitbans.c's on_button_redraw hook */
void unitbans_button_text(char *button, int l, int t, int r, int b, const char *s, int size, int bold, unsigned rgb);
void survival_hide_box(char *box);
void survival_fix_rules(char *sw);     /* its fixed, locked rules; nonukes.c before setup_game */
void survival_before_game(char *sw);   /* its battle director (added, white); nonukes.c, after it */
void unitbans_hide_box(void);
void ranks_set_hero(int p, int id, int slot); /* ranks.c: a Survival hero, player index p (script player - 1) */
int ranks_hero_squad(int p, int slot, char **out); /* its soldiers now, 0 when fallen */
void ranks_draw_hero_marks(void);       /* rankfx.c's redraw: the heroes' medallions */
void survival_hero_level(int p, int level); /* ranks.c, when the hero reaches a new level */
/* defenseramp.c */
void defenseramp_load_config(const char *ini_path);
void defenseramp_install(void);
/* attrition.c */
void attrition_load_config(const char *ini_path);
void attrition_install(void);
/* setup_memory.c (the game setup kept from the last game, teams left over cleared) */
void setup_memory_load_config(const char *ini_path);
void setup_memory_install(void);
void setup_memory_teams(char *sw); /* nonukes.c's setup_checks hook */

/* setup_layout.c (the setup's rules in place, the map picture, + / X for computer players) */
void setup_layout_load_config(const char *ini_path);
void setup_layout_install(void);
int survival_coop_test(void); /* survival.c: [survival] coop_test, Other Nations stays in its setup */
/* popcap.c (population limits up to 500, Military research scaled with the limit) */
extern int g_popcap_enabled;
void popcap_load_config(const char *ini_path);
void popcap_install(void);
void popcap_prepare(void); /* datacenter.c's calc_pop_cap hook, before the game's function */
/* datacenter.c (data-center mod: the Data Center and its Expansions) */
extern int g_dc_enabled;
void dc_load_config(const char *dir);
void dc_install(void);
/* building types of the three Data Center Expansions */
#define DC_EXP_POPULATION 0x1C0 /* El Dorado's slot, building 34 */
#define DC_EXP_COMMERCE   0x207 /* Courtyard Fountain's slot, building 105 */
#define DC_EXP_EFFICIENCY 0x1E6 /* the last scenario House (HOUSE35), building 72 */
/* the Tank Traps (entrenchment mod, 2026-11-05): a 1x1 building Citizens build from the military
   menu, in the Washington Monument's slot (the Data Center's until 2026-10-29). Computer players
   never plan it (entrench.c, LeaderData::type_avail). */
#define TANK_TRAPS        0x1C1 /* building 35 of buildingrules.xml */
/* the Expansions' technician, through entrench.c's and airdrop.c's hooks */
int dc_is_expansion(int type);
int dc_is_technician(int type);
int dc_hides_option(int code, int type);     /* Options::add */
void dc_make_options(char *building);         /* BuildOut::make_options */
int dc_group_builds(char *group, int type);   /* GroupData::count, for a build button */
int dc_action_build(char *group, int *a);     /* Group::action_build: 1 = handled */
void dc_frame(void);                          /* Objects::process_all */

/* airdrop.c (paradrop mod: the Airbase's Airdrop ability) */
extern int g_airdrop_enabled;
void airdrop_load_config(const char *dir);
void airdrop_install(void);
int airdrop_is_option(int code, int type);
int airdrop_cooldown_permille(void);
int airdrop_charges(int *bases); /* drops the local selection can call now; *bases = Airbases selected */
void airdrop_ui_tick(void);      /* once per rendered frame: re-arms the targeting after a drop */

/* airstrike.c (a strike button on the Airbase; aircraft take off together) */
void airstrike_load_config(const char *ini_path);
void airstrike_install(void);
int airstrike_wanted(void);              /* the button needs airdrop.c's make_options hook */
void airstrike_make_options(char *self); /* from airdrop.c's BuildOut::make_options hook */
int airstrike_area_wanted(void);         /* the area strike (right-drag circle from the Airbases) */
void airstrike_area_install(int drawing); /* from nukefx_install: 1 = its draw_underlays hook is in */
void airstrike_draw(void);               /* from nukefx.c's Nuke::draw_underlays hook, once a frame */

/* facing.c (smooth unit turning, render only) */
extern int g_facing_enabled;
void facing_load_config(const char *ini_path);
void facing_install(void);

/* entrench.c (entrenchment mod: the Sandbag Nest) */
extern int g_entrench_enabled;
void entrench_load_config(const char *dir);
void entrench_install(void);
int entrench_traps_hits_pct(char *o);
void ranks_forget_heroes(void);
/* cards.c: the Survival reward cards (boss waves and ruins) */
enum { CS_DMG, CS_TAKEN, CS_RATE, CS_HITS, CS_RANGE, CS_LOS, CS_REGEN };
enum { CC_UNIT, CC_HERO, CC_BUILD };
extern int g_cards_on;                       /* a card was picked this game: the bonuses are looked up */
int cards_bonus(int p, int cls, int cat, int stat); /* ranks.c: tenths of %, tiles or per mille */
int cards_min_level(int p);                  /* War School: the army's lowest level */
int cards_hero_extra(int p, int rider);      /* Reinforcements: soldiers more in the hero's squad */
int cards_timer(const char *name, int end, int now); /* survival.c's add_timer hook; -2 = not a card timer */
void cards_forget(void);                     /* survival.c: a new game */
void cards_install(void);
void cards_panel_create(char *iface, char *parent); /* qol.c, with the assistant panel */
int cards_panel_is(void *btn);
int cards_panel_redraw(void *btn);           /* panel.c's IFaceButton::on_redraw hook */
void cards_panel_click(void);                /* qol.c's on_button_clicked hook */
int ranks_has_hero(int p);
void ranks_refresh_hits(int p);
void ranks_hero_quarter_levels(int p, int q);
int survival_goal(void);               /* the Survival setup's goal: 0 Wonder, 1 Information Age, 2 time */          /* survival.c: a new game */    /* ranks.c's Wall::update_hits hook: the Tank Traps by age */
void entrench_frame(void);               /* from airdrop.c's Objects::process_all hook */
void entrench_make_options(char *self);  /* from airdrop.c's BuildOut::make_options hook */
/* the Entrench, Dig and Leave Nest buttons are crafts: airdrop.c's spell hooks hand them over
   (a = the hooked function's stack arguments: type, target id, target player, x, y) */
int entrench_is_craft(int type);
int entrench_caster(char *group, int type);
int entrench_validate(char *group, int *a);
void entrench_action(char *group, int *a);

/* ranks.c (veteran ranks; the bonuses are applied from the shared hooks of kills.c, entrench.c
   and airdrop.c) */
extern int g_ranks_enabled;
void ranks_load_config(const char *ini_path);
void ranks_install(void);
void ranks_frame(void);
int ranks_damage(char *attacker, int dmg);
int ranks_recharge(char *u, int r);
int ranks_range(char *u, int r);
void ranks_before_hit(char *victim, int *whole, int *part, int attacker_id);
void ranks_after_hit(char *victim, int before, int vmax, int was_decoy, int attacker_id, int attacker_p);
void ranks_draw_button(char *btn); /* from panel.c's IFaceButton::on_redraw hook: the portrait */
int ranks_draw_panel(char *panel, char *u, int kills, int show_kills); /* kills.c: one unit's right half */
void ranks_draw_insignia(char *o, short *rect); /* from prodbar.c: beside a building's health bar */

/* rankfx.c (the promotion effect over the map; drawing only) */
void rankfx_load_config(const char *ini_path);
void rankfx_install(void);
void rankfx_promoted(char *o, int level); /* from ranks.c when a unit or building ranks up */
int rankfx_anchor(char *o, float *x, float *y); /* o's health bar in the render manager's coordinates */
float rankfx_zoom(void);                         /* 1 at the closest zoom level */
void rf_add(const void *tex, float x, float y, float w, float h, unsigned color); /* add_smooth, type 1 */
void rankfx_console_to_rm(float *x, float *y); /* a health bar's point in the render manager's coordinates */
void ranks_draw_insignia_queue(void);           /* ranks.c, from rankfx.c's map window redraw */

/* heal.c (the General's Heal; started from ranks.c's SpellType::cast hook, run from airdrop.c's
   Objects::process_all) */
extern int g_heal_enabled;
void heal_draw_overhead(void); /* heal.c, from rankfx.c's map window redraw */
void heal_load_config(const char *ini_path);
void heal_start(char *general);
void heal_frame(void);
void heal_install(void);                    /* the hotkey */
const char *heal_hotkey(int code, int type); /* for panel.c: the letter on the Heal button */

/* quicksave.c (one key saves the game as "Quicksave"; single player and campaign) */
extern int g_quicksave_key;
void quicksave_load_config(const char *ini_path);
int quicksave_key(int key); /* from heal.c's Console::on_key_down hook: 1 = handled */

/* bigsel.c (selections and control groups beyond the game's 128 objects; single player) */
extern int g_bigsel_enabled;
void bigsel_load_config(const char *ini_path);
void bigsel_install(void);
void bigsel_tick(void);                            /* once per rendered frame */
void bigsel_after_add(char *self, int id, int p);  /* airdrop.c's SelectGroup::add hook */
int bigsel_has(char *group, int id, int p);        /* hover.c: the selection circle */
unsigned bigsel_gen(void);                         /* heal.c's key hook, around the game's handling */
void bigsel_after_key(unsigned gen);

/* placement.c (Shift + Farm: the ghost jumps to the next free plot of the block; Shift + drag:
   a line of Tank Traps) */
extern int g_farmsnap_enabled, g_ttline_enabled;
extern int g_place_extra; /* set while placement.c draws the extra ghosts of a line */
void placement_draw_ghosts(char *opts, void *orig_follows); /* airdrop.c's draw_cursor_follows hook */
void placement_tick(void);                                  /* once per rendered frame */
void farmsnap_load_config(const char *ini_path);
void farmsnap_install(void);

/* shove.c (idle units step aside for their own moving units; own units walk through each other) */
extern int g_make_way_enabled, g_pass_enabled;
void make_way_load_config(const char *ini_path);
void make_way_install(void);
void make_way_new_game(void); /* datacenter.c's Leaders::init hook: a new game */
int entrench_holds(char *u); /* entrench.c: a soldier held in a Nest */

/* formation.c (mixed groups move without a formation; formations are compact blocks) */
extern int g_formation_enabled;
void formation_load_config(const char *ini_path);
void formation_install(void);

/* hover.c */
extern int g_hover_enabled;
void hover_load_config(const char *ini_path);
void hover_install(void);
int hover_relation(int player); /* 0 = the local player, 1 = an ally, 2 = anyone else */

/* postfx.c (colour and sharpening in the game's tone mapper and FXAA shaders) */
extern int g_postfx_enabled;
void postfx_load_config(const char *ini_path);
void postfx_init(void);    /* at DLL load, before override_install */
void postfx_display(void); /* before the display is made (init_display_quick pre-hook) */
/* ao.c (contact and cloud shadows from the depth buffer, run from postfx's end_hdr hook) */
typedef struct {
    float radius, strength;            /* contact shadows: world units, 0..1 */
    float clouds, cover, size, speed;  /* cloud shadows: 0..1, share of the map, world units, units/s */
    float seconds;                     /* time for the drift */
} ao_params_t;
int ao_run(void *context, const ao_params_t *ap, void *depth, const float *proj, const float *viewm, int split,
           int view);
int camera_get_loc(float *x, float *y); /* ron_camera.c: the screen centre on the ground */
void camera_set_loc(float x, float y);

/* outline.c (an outline around the 3D model of the hovered unit or squad; d3dgl / D3D11) */
extern int g_outline_enabled;
void outline_load_config(const char *ini_path);
void outline_install(void);
/* treesway.c (tree tops sway in the wind) */
extern int g_tree_sway_enabled;
void tree_sway_load_config(const char *ini_path);
void tree_sway_install(void);

/* squadhp.c (a health bar over every soldier of a squad) */
extern int g_squad_hp_enabled;
void squad_hp_load_config(const char *ini_path);
void squad_hp_install(void);
int squad_hovered(int id, int player); /* the unit under the cursor is in the squad of (id, player) */

/* bribe.c */
extern int g_bribe_enabled;
void bribe_load_config(const char *ini_path);
void bribe_install(void);

/* follow.c */
void follow_load_config(const char *ini_path);
void follow_install(void);

/* rally.c */
extern int g_rally_enabled;
void rally_load_config(const char *ini_path);
void rally_install(void);

/* radar.c */
extern int g_radar_enabled;
void radar_load_config(const char *ini_path);
void radar_install(void);
void radar_draw_screen(void); /* rankfx.c's Console::on_redraw: the radar's filled marks */

/* costs.c */
extern int g_costs_enabled;
void costs_load_config(const char *ini_path);
void costs_install(void);

/* endstats.c */
extern int g_endstats_enabled;
void endstats_load_config(const char *ini_path);
void endstats_install(void);

/* prodbar.c */
extern int g_prodbar_enabled;
void prodbar_load_config(const char *ini_path);
void prodbar_install(void);
void prodbar_draw_icons(void); /* from rankfx.c's map window redraw */

/* romania.c */
extern int g_romania_enabled;
extern int g_num_tribes; /* nations in the game: 24, or 25 with Romania */
void romania_load_config(const char *dir);
void romania_install(void);
void romania_frame(void); /* from airdrop.c's Objects::process_all: unit names by age */
void crash_load_config(const char *ini_path); /* crash.c: [debug] crash_reports */
void crash_install(void);
void crash_test_now(void);    /* crash.c: [debug] crash_test=1 crashes at PLAY */      /* crash.c: the crash report filter; called again to re-arm it */
void stdio_raise(void);        /* override.c: ucrtbase's open FILE limit 512 -> 8192 */
void mem_log(const char *why); /* ron_camera.c: address space in use and largest free block, now */
void mem_frame(void);     /* ron_camera.c, the same hook: address space in the log once a minute */

/* cityrepair.c (Large and Major Cities repair their own buildings; a switch on the city panel) */
void cityrepair_load_config(const char *ini_path);
void cityrepair_install(void);          /* after ranks_install (Options::describe) */
int cityrepair_wanted(void);
void cityrepair_frame(void);            /* airdrop.c's Objects::process_all */
void cityrepair_make_options(char *self); /* airdrop.c's BuildOut::make_options */
int cityrepair_describe(const int *opt);  /* ranks.c's Options::describe: 1 = the text is ours */
int cityrepair_button_off(char *btn);     /* panel.c: the switch of cities that are off */
void cityrepair_draw_overhead(void);      /* rankfx.c's map window redraw: the pliers */
/* allyreq.c (a computer ally asks you for resources through a panel; Accept = the game's tribute) */
void allyreq_load_config(const char *ini_path);
void allyreq_frame(void);                       /* airdrop.c's Objects::process_all */
void allyreq_tick(void);                        /* once per rendered frame */
void allyreq_panel_create(char *iface, char *parent); /* qol.c, with the assistant panel */
int allyreq_panel_is(void *btn);
int allyreq_panel_redraw(void *btn);            /* panel.c's IFaceButton::on_redraw hook */
void allyreq_panel_click(void);                 /* qol.c's on_button_clicked hook */
int allyreq_marks_wanted(void);                 /* the allies' marks on the map (this machine only): */
void allyreq_draw_ground(void);                 /*   nukefx.c's Nuke::draw_underlays hook, the rings */
void allyreq_draw_labels(void);                 /*   rankfx.c's Console::on_redraw, the text */
int rankfx_project(float x, float y, float z, float *sx, float *sy); /* world -> map window pixels */
void synclog_load_config(const char *ini_path);
void synclog_install(void);                     /* synclog.c: desync logs survive wide letters in names */
void allyreq_install(void);                     /* joint attacks: Army::do_mustering's release_mustering call */
extern int g_allyreq_chat;                      /* g_hooks "ally_chat": the answers to attack / defence requests */
extern void *g_orig_ally_chat;
int __attribute__((thiscall)) hk_ally_chat(void *pkg, char *cmd);
/* play_button.c */
extern int g_play_enabled;
void play_load_config(const char *ini_path);
void play_install(void);

/* For asm stubs in the modules that install their own hooks (kills.c, qol.c): save every
   register, align esp to 16 for the C code (it uses movaps on stack locals), keep the
   original esp in ebx. After HOOK_ENTER: [ebx+0..31] = pushad (edi, esi, ebp, esp, ebx,
   edx, ecx, eax), [ebx+32] = return address, [ebx+36] = first stack argument. */
#define HOOK_ENTER                 \
    "    pushad\n"                 \
    "    mov ebx, esp\n"           \
    "    sub esp, 128\n"           \
    "    and esp, -16\n"           \
    "    movdqa [esp+0], xmm0\n"   \
    "    movdqa [esp+16], xmm1\n"  \
    "    movdqa [esp+32], xmm2\n"  \
    "    movdqa [esp+48], xmm3\n"  \
    "    movdqa [esp+64], xmm4\n"  \
    "    movdqa [esp+80], xmm5\n"  \
    "    movdqa [esp+96], xmm6\n"  \
    "    movdqa [esp+112], xmm7\n"
#define HOOK_LEAVE                 \
    "    movdqa xmm0, [esp+0]\n"   \
    "    movdqa xmm1, [esp+16]\n"  \
    "    movdqa xmm2, [esp+32]\n"  \
    "    movdqa xmm3, [esp+48]\n"  \
    "    movdqa xmm4, [esp+64]\n"  \
    "    movdqa xmm5, [esp+80]\n"  \
    "    movdqa xmm6, [esp+96]\n"  \
    "    movdqa xmm7, [esp+112]\n" \
    "    mov esp, ebx\n"           \
    "    popad\n"

/* Writes a 5-byte jmp at `at` to `to`; copies `n` whole instructions from `at` into `mem`
   followed by a jmp back, and returns `mem` (the trampoline). In ron_camera.c. */
void hook_jmp5(unsigned char *at, const void *to);
void *hook_trampoline(unsigned char *at, int n, unsigned char *mem);

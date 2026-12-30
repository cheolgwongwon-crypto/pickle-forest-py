/*
 * game.h - PICKLE FOREST DS (모여봐요 피클의 숲 DS) v1.1.1
 * State, rolling-log 3D world data, story, save and renderers.
 * Nintendo DS / DSi homebrew, pure C99 core (no libnds dependency here).
 *
 * A cozy Wild-World-style rolling-log 3D village adventure starring the 14
 * Korean-consonant Pickles (ㄱ..ㅎ).  The top screen is a software-rendered
 * rolling-log (curved horizon) 3D view; the bottom screen is a touch HUD
 * with minimap, quest tracker, dialogue portraits, fishing, house decorating
 * and the citizen dex.
 */
#ifndef PICKLE_FOREST_GAME_H
#define PICKLE_FOREST_GAME_H

#include <stdint.h>
#include "gfx.h"

/* key bits - identical layout to the NDS keypad register / libnds KEY_* */
#define GK_A      0x0001
#define GK_B      0x0002
#define GK_SELECT 0x0004
#define GK_START  0x0008
#define GK_RIGHT  0x0010
#define GK_LEFT   0x0020
#define GK_UP     0x0040
#define GK_DOWN   0x0080
#define GK_R      0x0100
#define GK_L      0x0200
#define GK_X      0x0400
#define GK_Y      0x0800

/* ------------------------------------------------------------- world ---- */
#define WORLD_W 24
#define WORLD_H 18
#define TILE_PX 16
#define WORLD_PX_W (WORLD_W * TILE_PX)   /* 384 */
#define WORLD_PX_H (WORLD_H * TILE_PX)   /* 288 */
#define VIEW_W 256
#define VIEW_H 192

#define CONS_COUNT 14
#define CONS_TOTAL 15          /* the 14 village Pickles + legendary ㅃ (빠밤이) */
#define CONS_SSANG 14          /* ㅃ 빠밤이 · 쌍비읍의 수호자 (Ch.7 awakening) */
#define BED_COUNT 3
#define GATHER_COUNT 6
#define FURN_COUNT 4
#define STR_COUNT_TOTAL 11
#define STR_COTTAGE_COUNT 6
#define ISLAND_STR_COUNT 2
#define BRAZIER_COUNT 3
#define ISLAND_RIDDLE_COUNT 2
#define FISH_KIND_COUNT 6
#define BOAT_CUTSCENE_FRAMES 300
#define TRUE_END_FRAMES 420

/* player */
#define PLAYER_SPEED_Q8 320     /* 1.25 px per 60 Hz frame (Q8) */
#define PLAYER_R 4              /* collision half-width in px */
#define SPAWN_X 264
#define SPAWN_Y 266
#define ARRIVAL_FRAMES 9999

/* day / night cycle (frames at 60 Hz): 80 s loop */
#define DAY_CYCLE 4800
#define DAY_SUNSET 3120         /* 52 s */
#define DAY_NIGHT 3840          /* 64 s */
#define TIME_DAY 0
#define TIME_SUNSET 1
#define TIME_NIGHT 2

/* economy & quests */
#define START_COINS 60
#define COINS_MAX 99999
#define SEEDS_START 3
#define CAP_ITEMS 99
#define CAP_SHARDS 3
#define CHEER_MAX 100
#define GREET_NEED 6
#define CHAPTER_MAX 9           /* 1..8 story + 9 true free play */
#define CHAPTER_COUNT 10
#define CHAPTER_FREE 9          /* after the true ending: endless cozy free play */
#define FESTIVAL_FRAMES 900     /* auto ending after 15 s of festival */
#define FESTIVAL_MIN 120        /* tree can be "talked to" after 2 s */
#define CREDITS_LEN 780

/* story flags */
#define F_SOUND         0x0001u
#define F_HAS_AXE       0x0002u
#define F_HAS_ROD       0x0004u
#define F_QF_ACTIVE     0x0008u
#define F_QS_ACTIVE     0x0010u
#define F_QD_ACTIVE     0x0020u
#define F_QF_DONE       0x0040u
#define F_QS_DONE       0x0080u
#define F_QD_DONE       0x0100u
#define F_HAS_PART      0x0200u
#define F_PART_GIVEN    0x0400u
#define F_LIGHT_LIT     0x0800u
#define F_GOLD_UNLOCKED 0x1000u
#define F_GOLD_GLOW     0x2000u
#define F_QUIZ_DONE     0x4000u
#define F_ENDING_SEEN   0x8000u
#define F_ALL_BITS_V1   0xFFFFu
/* ---- v1.1.0 expansion flags (high 16 bits, flags32 in save v2) ---- */
#define F_CH6_STARTED    0x00010000u  /* Ch.6 golden message intro script played */
#define F_CH6_MESSAGE    0x00020000u  /* 420 lighthouse golden message decoded */
#define F_BOAT_READY     0x00040000u  /* ㅍ readied the boat */
#define F_ISLAND_REACHED 0x00080000u  /* arrived on 비밀 섬 (Ch.7) */
#define F_RUNE_RIDDLE    0x00100000u  /* ancient rune: ㅈ/ㅂ island riddles */
#define F_RUNE_FISH      0x00200000u  /* ancient rune: rare island fish */
#define F_RUNE_BRAZIER   0x00400000u  /* ancient rune: 3 shrine braziers */
#define F_SSANG_AWAKENED 0x00800000u  /* ㅃ 빠밤이 awakened */
#define F_CH8_STARTED    0x01000000u  /* Ch.8 shrine chapter started */
#define F_SHRINE_DONE    0x02000000u  /* 조합의 제단 activated -> true ending */
#define F_TRUE_ENDING    0x04000000u  /* true ending + upgraded credits seen */
#define F_ISLAND_FREE    0x08000000u  /* 비밀 섬 free travel unlocked */
#define F_ISLAND_LANTERN 0x10000000u  /* 황금 420 island lantern toggle ON */
#define F_ALL_BITS       0x1FFFFFFFu
#define F_RUNES_ALL      (F_RUNE_RIDDLE | F_RUNE_FISH | F_RUNE_BRAZIER)
#define F_QUESTS_DONE   (F_QF_DONE | F_QS_DONE | F_QD_DONE)
#define F_QUESTS_ACTIVE (F_QF_ACTIVE | F_QS_ACTIVE | F_QD_ACTIVE)

/* -------------------------------------------------------------- save ---- */
#define SAVE_FILE_NAME "pickle_forest.sav"
#define SAVE_TMP_NAME  "pickle_forest.tmp"
#define SAVE_FILE_SIZE 160
#define SAVE_VERSION   2
#define SAVE_VERSION_V1 1
#define SAVE_V1_SIZE   120
#define SAVE_MAGIC     0x52464B50u   /* 'P','K','F','R' little endian */
#define SAVE_OFF_PX          12
#define SAVE_OFF_PY          14
#define SAVE_OFF_COINS       16
#define SAVE_OFF_RNG         20
#define SAVE_OFF_DAYTIME     24
#define SAVE_OFF_CHAPTER     26
#define SAVE_OFF_SEEDS       27
#define SAVE_OFF_WOOD        28
#define SAVE_OFF_BERRY       29
#define SAVE_OFF_FISH        30
#define SAVE_OFF_FISH_M2     31
#define SAVE_OFF_FISH_GOLD   32
#define SAVE_OFF_SHARDS      33
#define SAVE_OFF_Q_FLOWER    34
#define SAVE_OFF_Q_FISH      35
#define SAVE_OFF_Q_GATHER    36
#define SAVE_OFF_CHEER       37
#define SAVE_OFF_FLAGS       38
#define SAVE_OFF_GREET       40
#define SAVE_OFF_MET         42
#define SAVE_OFF_FRIEND      44
#define SAVE_OFF_FLOWERS     58
#define SAVE_OFF_GATHER      61
#define SAVE_OFF_FURN_OWNED  62
#define SAVE_OFF_FURN_PLACED 63
#define SAVE_OFF_QUIZ_IDX    64
#define SAVE_OFF_PCOLOR      65
#define SAVE_OFF_PNAME       66
#define SAVE_OFF_TNAME       90
#define SAVE_OFF_RESERVED_V1 114       /* v1: bytes 114..119 reserved zero */
/* ---- v1.1.0 v2 extension block (bytes 114..159) ---- */
#define SAVE_OFF_AREA        114       /* 0 = 피클의 숲, 1 = 비밀 섬 */
#define SAVE_OFF_RUNE_MASK   115       /* bits: 1 riddle, 2 fish, 4 brazier rune */
#define SAVE_OFF_BRAZIER_MASK 116      /* bits 0..2: 3 shrine braziers lit */
#define SAVE_OFF_RIDDLE_MASK 117       /* bits 0..1: ㅈ / ㅂ island riddle solved */
#define SAVE_OFF_FLAGS32     118       /* u32 full flags (low 16 == bytes 38..39) */
#define SAVE_OFF_FISH_M4     122       /* -4어 catches */
#define SAVE_OFF_FISH_SHARK  123       /* 황금 420 상어 catches */
#define SAVE_OFF_FRIEND_SSANG 124      /* ㅃ 빠밤이 friendship 0..5 */
#define SAVE_OFF_RESERVED    126       /* bytes 126..159 reserved zero (v2) */
#define SAVE_NAME_CAP        24

/* ---- TREVOR PET DS save link (trevor_pet.sav, "TRVP" v3, 336 bytes) ----
 * READ-ONLY cross-game link: PICKLE FOREST DS only reads trevor_pet.sav.
 *   0..3    magic 'T','R','V','P'
 *   4..5    version u16 LE (3 = v3; v1=126B / v2=192B are older saves)
 *   6..7    size u16 LE (336)
 *   8..11   CRC32 u32 LE over bytes 12..335 (IEEE, poly 0xEDB88320)
 *   16      stage (0 알, 1 아기, 2 꼬마, 3 프로)
 *   26..29  level u32 LE (1..99)
 *   180     secret_form (0 없음, 1 황금 왕, 2 사이버 420, 3 우주 트래버)
 *   322..325 owner name: up to 5 x 6-bit symbol ids packed little-endian
 *   326     owner_set (1 = owner name valid)
 */
#define PET_SAVE_FILE_NAME "trevor_pet.sav"
#define PET_SAVE_V1_SIZE   126
#define PET_SAVE_V2_SIZE   192
#define PET_SAVE_SIZE      336
#define PET_SAVE_VERSION   3
#define PET_SAVE_OFF_CRC       8
#define PET_SAVE_OFF_STAGE     16
#define PET_SAVE_OFF_LEVEL     26
#define PET_SAVE_OFF_FORM      180
#define PET_SAVE_OFF_OWNER     322
#define PET_SAVE_OFF_OWNER_SET 326
#define PET_SAVE_CRC_BASE      12

/* ------------------------------------------------------------ enums ----- */
typedef enum { ST_TITLE = 0, ST_ARRIVAL = 1, ST_PLAY = 2, ST_COUNT } GameState;

typedef enum {
    BOT_HUD = 0,
    BOT_DIALOGUE,
    BOT_FISH,
    BOT_DEX,
    BOT_BAG,
    BOT_HOUSE,
    BOT_CREDITS,
    BOT_PICKER,
    BOT_BOAT,          /* Ch.6 moonlit boat cutscene (rolling-log waves) */
    BOT_TRUE_ENDING,   /* Ch.8 grand golden starlight fireworks scene */
    BOT_COUNT
} BottomMode;

typedef enum {
    CONS_GIYEOK = 0, CONS_NIEUN, CONS_DIGEUT, CONS_RIEUL, CONS_MIEUM,
    CONS_BIEUP, CONS_SIOT, CONS_IEUNG, CONS_JIEUT, CONS_CHIEUT,
    CONS_KIEUK, CONS_TIEUT, CONS_PIEUP, CONS_HIEUH
} ConsId;

typedef enum { PC_MINT = 0, PC_SKY, PC_PINK, PC_GOLD, PC_COUNT } PlayerColor;

typedef enum { FURN_DESK = 0, FURN_BED, FURN_TANK, FURN_SERVER, FURN_COUNT_ENUM } FurnId;

typedef enum {
    T_GRASS = 0, T_MEADOW, T_STONE, T_DIRT, T_WATER, T_BRIDGE, T_SOIL, T_SAND, T_COUNT
} TileKind;

typedef enum { STR_HOUSE = 0, STR_SHOP, STR_SERVER, STR_JOHAB, STR_LIGHTHOUSE, STR_COTTAGE, STR_SHRINE, STR_LANTERN, STR_KIND_COUNT } StrKind;

typedef struct {
    uint8_t kind;           /* StrKind */
    uint8_t tx, ty, tw, th; /* tile footprint */
    int8_t cons;            /* resident/keeper ConsId or -1 */
} StructureDef;

typedef enum { PET_STAGE_EGG = 0, PET_STAGE_BABY, PET_STAGE_KID, PET_STAGE_PRO } PetStage;
typedef enum { PET_FORM_NONE = 0, PET_FORM_KING, PET_FORM_CYBER, PET_FORM_SPACE, PET_FORM_COUNT } PetForm;

typedef struct {
    int linked;
    int stage;
    int level;
    int secret_form;
    int owner_set;
    char owner[24];
} PetLink;

typedef enum {
    SFX_NONE = 0,
    SFX_STEP,       /* soft footstep */
    SFX_TALK,       /* dialogue blip */
    SFX_CHIME,      /* item / shard chime */
    SFX_SPLASH,     /* fishing cast / splash */
    SFX_CHAPTER,    /* chapter fanfare */
    SFX_SAVE,       /* save jingle */
    SFX_CLICK,      /* button confirm */
    SFX_ERROR,      /* cannot do / not enough coins */
    SFX_CAST,       /* cast line */
    SFX_BITE,       /* fish bite "!" */
    SFX_CATCH,      /* caught fish fanfare */
    SFX_PLANT,      /* planting seeds */
    SFX_GATHER,     /* picked up wood / berries */
    SFX_BUY,        /* bought furniture */
    SFX_FIREWORK,   /* festival firework pop */
    SFX_GOLD,       /* golden 420 glow */
    SFX_OPEN        /* open panel / door */
} SfxId;

typedef enum {
    DLG_NONE = 0,
    DLG_ARRIVE_NAME,     /* name chosen (custom opens the picker) */
    DLG_ARRIVE_TOWN,
    DLG_ARRIVE_COLOR,
    DLG_ARRIVE_WELCOME,  /* final welcome line finished -> enter world */
    DLG_CH1_INTRO,       /* first welcome page -> long 트래버 script */
    DLG_CH1_WELCOME,     /* choice -> starter tools, chapter 2, script continues */
    DLG_LIME_TALK,       /* arg 0 = accept choice, arg 1 = completion */
    DLG_SONA_TALK,
    DLG_DOTO_TALK,
    DLG_KI_TALK,         /* arg 1 = power core delivered */
    DLG_SHOP_TALK,       /* arg 1 = power core handed over */
    DLG_LIGHTHOUSE_TALK, /* arg 0 = switch choice, arg 1 = lit up */
    DLG_OMOK_TALK,       /* arg 0 = quiz start choice */
    DLG_QUIZ_Q,          /* arg = question index */
    DLG_QUIZ_CONT,       /* arg = next question index (3 = finish) */
    DLG_QUIZ_RESULT,     /* arg 1 = passed, 0 = retry */
    DLG_TRAVER_FEST,     /* arg 0 = "축제 시작!" choice */
    DLG_TREE_TALK,       /* 조합의 나무 */
    DLG_VILLAGER_TALK,   /* arg = ConsId generic chat */
    DLG_GREET_PAGE2,     /* arg = ConsId ch4 greeting page 2 */
    DLG_FEST_PAGE2,      /* arg = ConsId ch5 letter-song page 2 */
    DLG_FINALE,          /* Ch.5 finale script finished -> credits */
    /* ---- v1.1.0 expansion ---- */
    DLG_CH6_MESSAGE,     /* Ch.6 golden message decoded -> ㅍ at the dock */
    DLG_CH6_BOAT,        /* arg 0 = to island, 1 = back to village (choice) */
    DLG_RIDDLE_OPEN,     /* arg = riddle idx (ㅈ=0, ㅂ=1) accept choice */
    DLG_RIDDLE_Q,        /* arg = riddle idx: 3-option answer page */
    DLG_RIDDLE_FB,       /* arg = riddle idx * 2 + correct -> feedback done */
    DLG_SHRINE_TALK,     /* arg 0 = activate choice (Ch.8) */
    DLG_TRUE_FINALE,     /* Ch.8 shrine memory script -> grand true ending */
    DLG_SSANG_AWAKEN     /* ㅃ awakening script finished -> Ch.8 */
} DlgAction;

typedef enum {
    ACT_NONE = 0,
    ACT_TALK,           /* arg = ConsId */
    ACT_GATHER,         /* arg = spot index */
    ACT_FLOWER,         /* arg = bed index */
    ACT_FISH,
    ACT_HOUSE_DOOR,
    ACT_SHOP_DOOR,
    ACT_SERVER_DOOR,
    ACT_LIGHTHOUSE,
    ACT_JOHAB,
    /* ---- v1.1.0 expansion ---- */
    ACT_SHRINE,         /* 조합의 제단 (island) */
    ACT_LANTERN,        /* 황금 420 shrine lantern (island) */
    ACT_BRAZIER,        /* arg = 0..2 ancient shrine braziers */
    ACT_BOAT            /* ㅍ's boat / dock boat icon */
} ActKind;

#define DLG_MAX_CHOICE 4
#define DLG_CHOICE_CAP 28

/* One page of a multi-beat dialogue script (static const tables in game.c) */
typedef struct {
    int8_t speaker;                 /* ConsId, or -1 for the narrator */
    int8_t expr;                    /* 0 normal 1 happy 2 surprise 3 sad 4 wink */
    int8_t nchoice;                 /* 0..3 */
    int8_t action;                  /* DlgAction for a choice page */
    int16_t arg;
    const char *text;
    const char *choice[3];
} ScriptPage;

typedef struct {
    int active;
    int speaker;                    /* ConsId or -1 for the narrator */
    char name[32];
    int expr;                       /* 0 normal 1 happy 2 surprise 3 sad 4 wink */
    char text[256];
    int text_len;                   /* code points */
    int shown;                      /* code points revealed by typewriter */
    int nchoice;
    char choice[DLG_MAX_CHOICE][DLG_CHOICE_CAP];
    int sel;
    int action;
    int arg;
    /* multi-page script continuation (NULL for a one-shot dialogue) */
    const ScriptPage *script;
    int script_len;
    int script_idx;
    int script_end_action;
    int script_end_arg;
} Dialogue;

typedef struct {
    int x, y, vx, vy, life, col, kind;  /* kind 0 star, 1 firework spark, 2 gold */
} Particle;

#define PART_MAX 48

typedef struct {
    /* ---- persistent (pickle_forest.sav) ---- */
    int px, py;                     /* player feet position (world px) */
    uint32_t coins;
    uint32_t rng;
    int day_time;                   /* 0..DAY_CYCLE-1 */
    int chapter;                    /* 1..5, CHAPTER_FREE */
    uint32_t flags;
    int seeds, wood, berry;
    int fish, fish_m2, fish_gold;
    int shards;
    int quest_flower, quest_fish, quest_gather;
    int cheer;
    uint16_t greet_mask;
    uint16_t met_mask;
    uint8_t friendship[CONS_TOTAL];
    uint8_t flower_state[BED_COUNT];
    int flower_timer[BED_COUNT];    /* session only: sprout -> bloom */
    int gather_mask;                /* 6 bits */
    int furn_owned;                 /* 4 bits */
    int furn_placed;                /* 4 bits */
    int quiz_idx;                   /* 0..3 */
    int player_color;
    char player_name[SAVE_NAME_CAP];
    char town_name[SAVE_NAME_CAP];
    int save_loaded;
    /* ---- v1.1.0 expansion persistent (save v2) ---- */
    int area;                       /* 0 = 피클의 숲, 1 = 비밀 섬 */
    int rune_mask;                  /* bits 1 riddle, 2 fish, 4 brazier rune */
    int brazier_mask;               /* bits 0..2 shrine braziers lit */
    int riddle_mask;                /* bits 0..1 ㅈ/ㅂ island riddles solved */
    int fish_m4;                    /* -4어 catches */
    int fish_shark;                 /* 황금 420 상어 catches */
    int migrated_v1;                /* session: imported from a v1.0.0 save */

    /* ---- session ---- */
    int state;                      /* GameState */
    int bot_mode;                   /* BottomMode */
    int frames;
    int cam_x_q8;                   /* smoothed camera X (world px Q8) */
    int camera_snap;                /* 1 = snap camera next update */
    int pdir;                       /* 0 down 1 up 2 left 3 right */
    int pwalk;                      /* walk frame toggle */
    int pwalk_timer;
    int moving;
    int stepx_acc, stepy_acc;       /* sub-pixel walk accumulators (Q8) */

    /* arrival cutscene */
    int arrival_step;               /* 0 name, 1 town, 2 color, 3 welcome */
    int arrival_frames;
    int arrival_fade;               /* frames of fade into the world (0 = not) */

    /* title */
    int title_sel;
    int gold_combo_latch;

    /* banners / toasts */
    int chapter_banner_frames;
    char chapter_banner[64];
    char toast[96];
    int toast_frames;

    /* dialogue */
    Dialogue dlg;

    /* inline picker (custom name / town) */
    int picker_for;                 /* 0 name, 1 town */
    int picker_sel;                 /* 0..22 (20 tiles + 3 controls) */
    char picker_buf[SAVE_NAME_CAP];
    int picker_len;

    /* fishing minigame */
    int fish_phase;                 /* 0 waiting, 1 bite, 2 result */
    int fish_timer;
    int fish_wait;
    int fish_bar;                   /* 0..100 marker */
    int fish_dir;
    int fish_zone;                  /* sweet zone centre 0..100 */
    int fish_zone_w;                /* half width */
    int fish_kind;                  /* 0 plain, 1 -2어, 2 황금 420 붕어 */
    int fish_anim;

    /* dex / house / quiz */
    int dex_sel;
    int house_sel;
    int quiz_correct;

    /* expansion cutscenes (session) */
    int boat_frames;
    int boat_dir;                   /* 0 = village -> island, 1 = island -> village */
    int true_end_frames;

    /* festival & ending */
    int festival_frames;
    int fest_mask;                  /* 14 bits: whose 자음 노래 was heard */
    int finale_started;
    int credits_timer;
    int gold_glow_frames;
    int wave_frames;                /* ㅌ waving hello after arrival */

    /* particles */
    Particle parts[PART_MAX];
    int part_n;

    /* near action context (recomputed each update) */
    int act_kind;
    int act_arg;
    int act_wx, act_wy, act_hy;

    /* save handshake (platform) */
    int save_available;
    int save_request;
    int save_dirty;
    int save_manual;

    uint8_t sfx[8];
    int sfx_n;

    /* read-only TREVOR PET DS link */
    PetLink pet;
} Game;

typedef struct {
    uint16_t keys_down;
    uint16_t keys_held;
    int touch;
    int touch_down;
    int tx, ty;
} GameInput;

/* ------------------------------------------------------------- layout --- */
/* HUD (bottom screen) */
#define HUD_MM_X 4
#define HUD_MM_Y 4
#define HUD_MM_W 100
#define HUD_MM_H 76
#define HUD_CH_X 108
#define HUD_CH_Y 4
#define HUD_CH_W 144
#define HUD_CH_H 76
#define HUD_BAG_X 4
#define HUD_BAG_Y 82
#define HUD_BAG_W 248
#define HUD_BAG_H 28
#define HUD_ST_X 4
#define HUD_ST_Y 112
#define HUD_ST_W 248
#define HUD_ST_H 24
#define HUD_HINT_Y 142
#define HUD_BTN_Y 150
#define HUD_BTN_W 60
#define HUD_BTN_H 36
#define HUD_BTN_X0 2
#define HUD_BTN_GAP 4

/* dialogue choice buttons */
#define DLG_BTN_X 10
#define DLG_BTN_W 236

/* dex overlay */
#define DEX_PANEL_X 2
#define DEX_PANEL_Y 1
#define DEX_PANEL_W 252
#define DEX_PANEL_H 190
#define DEX_COL0_X 4
#define DEX_COL1_X 128
#define DEX_CELL_W 124
#define DEX_CELL_H 21
#define DEX_ROW_Y0 17
#define DEX_CLOSE_X 212
#define DEX_CLOSE_Y 2
#define DEX_CLOSE_W 38
#define DEX_CLOSE_H 14
#define DEX_LEG_X 54
#define DEX_LEG_Y 2
#define DEX_LEG_W 64
#define DEX_LEG_H 13

/* house interior */
#define HOUSE_ROOM_X 8
#define HOUSE_ROOM_Y 26
#define HOUSE_ROOM_W 240
#define HOUSE_ROOM_H 134
#define HOUSE_CLOSE_X 196
#define HOUSE_CLOSE_Y 4
#define HOUSE_CLOSE_W 54
#define HOUSE_CLOSE_H 18
#define HOUSE_SLOT_X0 16
#define HOUSE_SLOT_Y0 42
#define HOUSE_SLOT_W 108
#define HOUSE_SLOT_H 56
#define HOUSE_SLOT_DX 116
#define HOUSE_SLOT_DY 62

/* title bottom buttons */
#define TI_NEW_X 44
#define TI_NEW_Y 40
#define TI_NEW_W 168
#define TI_NEW_H 32
#define TI_CONT_X 44
#define TI_CONT_Y 78
#define TI_CONT_W 168
#define TI_CONT_H 32
#define TI_SND_X 44
#define TI_SND_Y 116
#define TI_SND_W 168
#define TI_SND_H 26

/* picker grid */
#define PICKER_COLS 5
#define PICKER_ROWS 4
#define PICKER_TILE_W 46
#define PICKER_TILE_H 24
#define PICKER_TILE_X0 7
#define PICKER_TILE_Y0 40
#define PICKER_TILE_GX 3
#define PICKER_TILE_GY 3
#define PICKER_CTRL_Y 158
#define PICKER_CTRL_W 74
#define PICKER_CTRL_H 24
#define PICKER_CTRL_X0 10
#define PICKER_CTRL_GX 7

/* fishing cancel button */
#define FISH_CANCEL_X 196
#define FISH_CANCEL_Y 4
#define FISH_CANCEL_W 54
#define FISH_CANCEL_H 16

/* ---------------------------------------------------------- lifecycle --- */
void game_init(Game *g);
void game_set_save_available(Game *g, int ok);
void game_save_done(Game *g, int ok, int manual);
void game_update(Game *g, const GameInput *in);
void game_render_top(const Game *g, uint16_t *fb);
void game_render_bottom(const Game *g, uint16_t *fb);

/* ------------------------------------------------------- flow / story --- */
void game_new_game(Game *g);          /* title -> arrival cutscene */
int  game_continue(Game *g);          /* 1 if a loaded save can be entered */
int  game_get_action(const Game *g, int *arg_out);
int  game_action(Game *g);
void game_talk_to(Game *g, int cons);
int  day_phase(int day_time);
const char *time_name(int phase);
int  greet_count(const Game *g);
void game_toast(Game *g, const char *text);
void game_set_banner(Game *g, const char *text);
void game_add_particle(Game *g, int x, int y, int vx, int vy, int life, int col, int kind);
void game_start_festival(Game *g);
void game_start_credits(Game *g);
void game_finish_credits(Game *g);

/* dialogue helpers */
void game_start_dialogue(Game *g, int speaker, int expr, const char *text, int action, int arg);
void game_start_script(Game *g, const ScriptPage *pages, int n, int end_action, int end_arg);
void dlg_script_advance(Game *g);
void dlg_add_choice(Game *g, const char *label);
void dlg_btn_rect(int n, int idx, int *x, int *y, int *w, int *h);
const char *dlg_speaker_label(const Game *g, char *buf);

/* content tables */
extern const char *const cons_glyph[CONS_TOTAL];
extern const uint8_t cons_rgb[CONS_TOTAL][3];
extern const char *const cons_name[CONS_TOTAL];
extern const char *const cons_role[CONS_TOTAL];
extern const char *const cons_fav[CONS_TOTAL];
extern const char *const cons_greet[CONS_TOTAL];
uint16_t cons_color(int c);
extern const char *const player_color_name[PC_COUNT];
extern const uint8_t player_color_rgb[PC_COUNT][3];
extern const char *const furn_name[FURN_COUNT];
extern const int furn_cost[FURN_COUNT];
extern const char *const furn_desc[FURN_COUNT];
extern const char *const fish_name[FISH_KIND_COUNT];
extern const int fish_reward[FISH_KIND_COUNT];
extern const char *const quiz_q[3];
extern const char *const quiz_opt[3][3];
extern const int quiz_ans[3];
extern const char *const chapter_titles[CHAPTER_COUNT];
extern const StructureDef str_defs[STR_COUNT_TOTAL];
extern const StructureDef island_str_defs[ISLAND_STR_COUNT];
extern const uint8_t brazier_tiles[BRAZIER_COUNT][2];
extern const char *const island_riddle_q[ISLAND_RIDDLE_COUNT];
extern const char *const island_riddle_opt[ISLAND_RIDDLE_COUNT][3];
extern const int island_riddle_ans[ISLAND_RIDDLE_COUNT];
extern const uint8_t bed_tiles[BED_COUNT][2];
extern const uint8_t spot_tiles[GATHER_COUNT][3]; /* kind(0 wood,1 berry), tx, ty */

/* map helpers */
int  map_tile_kind(int tx, int ty);
int  map_char(int tx, int ty);
int  map_char_area(int area, int tx, int ty);
int  map_char_cur(const Game *g, int tx, int ty);
int  map_tile_kind_area(int area, int tx, int ty);
int  map_tile_kind_cur(const Game *g, int tx, int ty);
int  map_walkable(const Game *g, int tx, int ty);
int  map_bed_index(int tx, int ty);
void structure_anchor(int idx, int *ax, int *ay);
void island_structure_anchor(int idx, int *ax, int *ay);
void npc_pos(const Game *g, int cons, int *wx, int *wy, int *hop);
int  npc_active(const Game *g, int cons);
void boat_pos(const Game *g, int *wx, int *wy);
void brazier_center(int i, int *wx, int *wy);
int  bed_center(int i, int *wx, int *wy);
int  spot_center(int i, int *wx, int *wy);

/* UI rect helpers (shared by renderer and tests) */
void hud_btn_rect(int idx, int *x, int *y, int *w, int *h);
void title_btn_rect(int idx, int *x, int *y, int *w, int *h);
void dex_cell_rect(int idx, int *x, int *y, int *w, int *h);
void furn_slot_rect(int idx, int *x, int *y, int *w, int *h);
void picker_tile_rect(int idx, int *x, int *y, int *w, int *h);
void picker_ctrl_rect(int idx, int *x, int *y, int *w, int *h);
void dex_legend_rect(int *x, int *y, int *w, int *h);
const char *picker_tile_label(int for_kind, int idx);
const char *picker_ctrl_label(int idx);

/* save */
uint32_t game_crc32(const uint8_t *data, int len);
int  game_export_save(const Game *g, uint8_t *buf, int cap);
int  game_import_save(Game *g, const uint8_t *buf, int len);

/* text helpers / story audit */
int  game_text_wrap(const char *s, int maxw, char lines[][72], int max_lines);
int  game_story_audit(void);

/* TREVOR PET DS read-only link */
int  pet_link_parse(const uint8_t *buf, int len, PetLink *out);
void game_link_pet_info(Game *g, const PetLink *info);
const char *pet_stage_name(int stage);
const char *pet_form_name(int form);
void game_pet_badge_line(const Game *g, char *buf);

#endif /* PICKLE_FOREST_GAME_H */

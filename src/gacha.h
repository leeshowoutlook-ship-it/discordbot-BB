#pragma once
#include "types.h"
#include "chips.h"
#include <random>
#include <vector>
#include <string>
#include <fstream>
#include <algorithm>
#include <nlohmann/json.hpp>

// ─── Equipment item definitions ───────────────────────────────────────────────

struct GachaItem {
    std::string key;        // "EQ_W_A_SR"
    std::string name;
    std::string slot;       // W/G/C/S/K/R
    std::string rarity;     // C/R/SR/UR
    std::string set_tag;    // A/B/C, "" for K
    std::string set_name;   // 堅韌/生命/衝鋒
    int         stat_val;
    std::string stat_type;  // "atk"/"hp"/"def"
    std::string image_url;
    int         item_id = 0;
};

// Image URLs for 衝鋒套裝 SR/UR (provided by owner, may expire)
#define IMG_SR_W_C "https://media.discordapp.net/attachments/1514918524164898966/1521775721838546974/1402017.png?ex=6a460f95&is=6a44be15&hm=ba19cda12d44b39d2ef6d7b483c7cdddfc9efcf4751f887d85c3fe23e8654905&=&format=webp&quality=lossless&width=62&height=60"
#define IMG_SR_G_C "https://media.discordapp.net/attachments/1514918524164898966/1521775722388131840/1082168.png?ex=6a460f95&is=6a44be15&hm=ec9fafea788b680045598c0400fceaf62ca38a17b063c7392c09e174e055a9fd&=&format=webp&quality=lossless&width=56&height=60"
#define IMG_SR_C_C "https://media.discordapp.net/attachments/1514918524164898966/1521775722123755570/1052075.png?ex=6a460f95&is=6a44be15&hm=a708874d2b8b124f981444d3c87aa52b125d15288672a286dcc7c98b7278ba06&=&format=webp&quality=lossless&width=52&height=62"
#define IMG_SR_S_C "https://media.discordapp.net/attachments/1514918524164898966/1521775721498935456/1072355.png?ex=6a460f95&is=6a44be15&hm=ddee6379144cc03da7b7719fc3084922b35449283fa5ca6abc560f65f34a39ec&=&format=webp&quality=lossless&width=54&height=62"
#define IMG_UR_W_C "https://media.discordapp.net/attachments/1514918524164898966/1521767086144229386/1402153.png?ex=6a46078a&is=6a44b60a&hm=1fbcd084a411d9dc2bf00cb9a1d01588eba5a1bd0bc3d33d4b12bf37b72eff40&=&format=webp&quality=lossless&width=76&height=76"
#define IMG_UR_G_C "https://media.discordapp.net/attachments/1514918524164898966/1521767086848999524/1082613.png?ex=6a46078a&is=6a44b60a&hm=049361533a728f530b44aae4a0ceae8f8299d62f0fee1f1cdd6af590f04d8e59&=&format=webp&quality=lossless&width=62&height=60"
#define IMG_UR_C_C "https://media.discordapp.net/attachments/1514918524164898966/1521767086454472715/1052807.png?ex=6a46078a&is=6a44b60a&hm=07f430ed174f5d2d609c44614897c48cf86885cf7a6342c62048e3531c4e9aca&=&format=webp&quality=lossless&width=62&height=68"
#define IMG_UR_S_C "https://media.discordapp.net/attachments/1514918524164898966/1521767087222034482/1072972.png?ex=6a46078a&is=6a44b60a&hm=be927c1c2feea959244f79ae429afc7637a5026f6ae32456daaeab8d6b805cfa&=&format=webp&quality=lossless&width=52&height=64"
// 生命套裝 (B) SR/UR images
#define IMG_SR_W_B "https://media.discordapp.net/attachments/1514918524164898966/1522055829925134486/1452021.png?ex=6a471474&is=6a45c2f4&hm=decc1b68362fa8239d5b78563628ac9c3f3b961e2199def3e0b15d955ee08c78&=&format=webp&quality=lossless&width=66&height=64"
#define IMG_SR_G_B "https://media.discordapp.net/attachments/1514918524164898966/1522055829661024286/1082108.png?ex=6a471474&is=6a45c2f4&hm=e9663e9214437f5509132d8e8ef6ede9862cafe8e29a9ae249633141a85f57de&=&format=webp&quality=lossless&width=52&height=58"
#define IMG_SR_C_B "https://media.discordapp.net/attachments/1514918524164898966/1522055829384073256/1051065.png?ex=6a471474&is=6a45c2f4&hm=45f7c8a51e6a67e2d5aba0818613cbc41c16dfb5e5b847e4acf1f1c46dd84311&=&format=webp&quality=lossless&width=52&height=64"
#define IMG_SR_S_B "https://media.discordapp.net/attachments/1514918524164898966/1522055829115633734/1072167.png?ex=6a471474&is=6a45c2f4&hm=4ee6e6a6f8c013a38ad3a5db1df88b8de6043d33e447c4c680b33d55c7fd6567&=&format=webp&quality=lossless&width=52&height=58"
#define IMG_UR_W_B "https://media.discordapp.net/attachments/1514918524164898966/1522055343453114408/1452172.png?ex=6a471400&is=6a45c280&hm=460633908a3db0bf29840ddc6ac501517287d371412d4b5cf3dbfde28c41cf3d&=&format=webp&quality=lossless&width=72&height=72"
#define IMG_UR_G_B "https://media.discordapp.net/attachments/1514918524164898966/1522055344174399538/1082236.png?ex=6a471400&is=6a45c280&hm=cef73bf5745e9ddfbd45d07caf494f068a8ef3ec9d9aae6fb54b890138fe8eee&=&format=webp&quality=lossless&width=58&height=60"
#define IMG_UR_C_B "https://media.discordapp.net/attachments/1514918524164898966/1522055343922745384/1052157.png?ex=6a471400&is=6a45c280&hm=1fb513402a806a1811d6fed78c62f1365e254c85495ba90a64fadfa5d4f29e16&=&format=webp&quality=lossless&width=58&height=60"
#define IMG_UR_S_B "https://media.discordapp.net/attachments/1514918524164898966/1522055344438775928/1072357.png?ex=6a471400&is=6a45c280&hm=3b1922aa595c1d62bbe9f13a0c025ad6f33f469d81c2fbad0caafb15b453c936&=&format=webp&quality=lossless&width=52&height=60"
// 堅韌套裝 (A) SR/UR images
#define IMG_SR_W_A "https://media.discordapp.net/attachments/1514918524164898966/1522116104816951458/1312009.png?ex=6a474c96&is=6a45fb16&hm=d456bce396a15a586537a416f074c3fa8afea0d2c9579b679aed184ecebe3d19&=&format=webp&quality=lossless"
#define IMG_SR_G_A "https://media.discordapp.net/attachments/1514918524164898966/1522116105475326122/1082024.png?ex=6a474c97&is=6a45fb17&hm=d230245ad64d3c0e85c9cf6ddf8e7e71ba64e909785726cffdd0904fd16da1b9&=&format=webp&quality=lossless"
#define IMG_SR_C_A "https://media.discordapp.net/attachments/1514918524164898966/1522116105861074974/1051063.png?ex=6a474c97&is=6a45fb17&hm=30ff0e3b50355e1a39df0554564965fcf02d5c6954738c889619821604195e5b&=&format=webp&quality=lossless"
#define IMG_SR_S_A "https://media.discordapp.net/attachments/1514918524164898966/1522116105177403512/1072151.png?ex=6a474c97&is=6a45fb17&hm=e637a0745e8250b00173bd25270418bdc80d392effda55c9ba8851ca645ac896&=&format=webp&quality=lossless"
#define IMG_UR_W_A "https://media.discordapp.net/attachments/1514918524164898966/1522114180025548850/1412026.png?ex=6a474acc&is=6a45f94c&hm=dbc89978fb161ec08b1e3142aa5c3e08fe5ea69562ed13a0cc723230b4c6d7b4&=&format=webp&quality=lossless"
#define IMG_UR_G_A "https://media.discordapp.net/attachments/1514918524164898966/1522114180625469480/1082540.png?ex=6a474acc&is=6a45f94c&hm=fc27e5a0909d6d48572b8add93d9c5eb299b73139f04bd4d98109e53354fa0e4&=&format=webp&quality=lossless"
#define IMG_UR_C_A "https://media.discordapp.net/attachments/1514918524164898966/1522114180331602000/1052071.png?ex=6a474acc&is=6a45f94c&hm=4a4fffde8338c8e5c407a3f4d29da72e83ff611d1f228223335d621a3d88a87e&=&format=webp&quality=lossless"
#define IMG_UR_S_A "https://media.discordapp.net/attachments/1514918524164898966/1522114181040570479/1072215.png?ex=6a474acc&is=6a45f94c&hm=75886683242859bf0bcba5494d80e37c342d73d84acabfe4c86727a0585b1f15&=&format=webp&quality=lossless"

static const std::vector<GachaItem> GACHA_ITEMS = {
    // ── 堅韌套裝 (A) ─────────────────────────────────────────────────────────
    {"EQ_W_A_C",  "破爛的堅韌武器","W","C", "A","堅韌", 1,"atk","",  91001},
    {"EQ_W_A_R",  "一般的堅韌武器","W","R", "A","堅韌", 2,"atk","",  91002},
    {"EQ_W_A_SR", "高山巨木之斧",  "W","SR","A","堅韌", 3,"atk",IMG_SR_W_A, 91003},
    {"EQ_W_A_UR", "闢天裂地王斧",  "W","UR","A","堅韌", 6,"atk",IMG_UR_W_A, 91004},
    {"EQ_G_A_R",  "一般的堅韌手套","G","R", "A","堅韌", 1,"atk","",  91011},
    {"EQ_G_A_SR", "高山巨木手套",  "G","SR","A","堅韌", 2,"atk",IMG_SR_G_A, 91012},
    {"EQ_G_A_UR", "闢天裂地手套",  "G","UR","A","堅韌", 4,"atk",IMG_UR_G_A, 91013},
    {"EQ_C_A_C",  "破爛的堅韌套服","C","C", "A","堅韌", 5,"hp", "",  91021},
    {"EQ_C_A_R",  "一般的堅韌套服","C","R", "A","堅韌",10,"hp", "",  91022},
    {"EQ_C_A_SR", "高山巨木套服",  "C","SR","A","堅韌",15,"hp", IMG_SR_C_A, 91023},
    {"EQ_C_A_UR", "闢天裂地套服",  "C","UR","A","堅韌",30,"hp", IMG_UR_C_A, 91024},
    {"EQ_S_A_R",  "一般的堅韌之靴","S","R", "A","堅韌", 5,"hp", "",  91031},
    {"EQ_S_A_SR", "高山巨木之靴",  "S","SR","A","堅韌",10,"hp", IMG_SR_S_A, 91032},
    {"EQ_S_A_UR", "闢天裂地之靴",  "S","UR","A","堅韌",20,"hp", IMG_UR_S_A, 91033},
    // ── 生命套裝 (B) ─────────────────────────────────────────────────────────
    {"EQ_W_B_C",  "破爛的生命武器","W","C", "B","生命", 1,"atk","",  92001},
    {"EQ_W_B_R",  "一般的生命武器","W","R", "B","生命", 2,"atk","",  92002},
    {"EQ_W_B_SR", "生機湧現之弓",  "W","SR","B","生命", 3,"atk",IMG_SR_W_B, 92003},
    {"EQ_W_B_UR", "生生不息魔弓",  "W","UR","B","生命", 6,"atk",IMG_UR_W_B, 92004},
    {"EQ_G_B_R",  "一般的生命手套","G","R", "B","生命", 1,"atk","",  92011},
    {"EQ_G_B_SR", "生機湧現手套",  "G","SR","B","生命", 2,"atk",IMG_SR_G_B, 92012},
    {"EQ_G_B_UR", "生生不息手套",  "G","UR","B","生命", 4,"atk",IMG_UR_G_B, 92013},
    {"EQ_C_B_C",  "破爛的生命套服","C","C", "B","生命", 5,"hp", "",  92021},
    {"EQ_C_B_R",  "一般的生命套服","C","R", "B","生命",10,"hp", "",  92022},
    {"EQ_C_B_SR", "生機湧現套服",  "C","SR","B","生命",15,"hp", IMG_SR_C_B, 92023},
    {"EQ_C_B_UR", "生生不息套服",  "C","UR","B","生命",30,"hp", IMG_UR_C_B, 92024},
    {"EQ_S_B_R",  "一般的生命之靴","S","R", "B","生命", 5,"hp", "",  92031},
    {"EQ_S_B_SR", "生機湧現之靴",  "S","SR","B","生命",10,"hp", IMG_SR_S_B, 92032},
    {"EQ_S_B_UR", "生生不息之靴",  "S","UR","B","生命",20,"hp", IMG_UR_S_B, 92033},
    // ── 衝鋒套裝 (C) ─────────────────────────────────────────────────────────
    {"EQ_W_C_C",  "破爛的衝鋒武器","W","C", "C","衝鋒", 1,"atk","",  93001},
    {"EQ_W_C_R",  "一般的衝鋒武器","W","R", "C","衝鋒", 2,"atk","",  93002},
    {"EQ_W_C_SR", "血斬萬人之刃",  "W","SR","C","衝鋒", 3,"atk",IMG_SR_W_C, 93003},
    {"EQ_W_C_UR", "撼天震地聖劍",  "W","UR","C","衝鋒", 6,"atk",IMG_UR_W_C, 93004},
    {"EQ_G_C_R",  "一般的衝鋒手套","G","R", "C","衝鋒", 1,"atk","",  93011},
    {"EQ_G_C_SR", "血斬萬人手套",  "G","SR","C","衝鋒", 2,"atk",IMG_SR_G_C, 93012},
    {"EQ_G_C_UR", "撼天震地手套",  "G","UR","C","衝鋒", 4,"atk",IMG_UR_G_C, 93013},
    {"EQ_C_C_C",  "破爛的衝鋒套服","C","C", "C","衝鋒", 5,"hp", "",  93021},
    {"EQ_C_C_R",  "一般的衝鋒套服","C","R", "C","衝鋒",10,"hp", "",  93022},
    {"EQ_C_C_SR", "血斬萬人套服",  "C","SR","C","衝鋒",15,"hp", IMG_SR_C_C, 93023},
    {"EQ_C_C_UR", "撼天震地套服",  "C","UR","C","衝鋒",30,"hp", IMG_UR_C_C, 93024},
    {"EQ_S_C_R",  "一般的衝鋒之靴","S","R", "C","衝鋒", 5,"hp", "",  93031},
    {"EQ_S_C_SR", "血斬萬人之靴",  "S","SR","C","衝鋒",10,"hp", IMG_SR_S_C, 93032},
    {"EQ_S_C_UR", "撼天震地之靴",  "S","UR","C","衝鋒",20,"hp", IMG_UR_S_C, 93033},
    // ── 江湖套裝 (D) ─────────────────────────────────────────────────────────
    // 合成限定（不可抽取）：只有 UR 一階，不進轉蛋池／星星池，取得方式另外設計
    {"EQ_W_D_UR", "佚名俠客之刃",  "W","UR","D","江湖", 6,"atk","",  94104},
    {"EQ_G_D_UR", "佚名俠客之拳套","G","UR","D","江湖", 4,"atk","",  94113},
    {"EQ_C_D_UR", "佚名俠客之袍",  "C","UR","D","江湖",30,"hp", "",  94124},
    {"EQ_S_D_UR", "佚名俠客之靴",  "S","UR","D","江湖",20,"hp", "",  94133},
    // ── 赫耳墨斯套裝 (E) ─────────────────────────────────────────────────────
    // 合成限定（不可抽取）：只有 UR 一階，不進轉蛋池／星星池，取得方式另外設計
    {"EQ_W_E_UR", "赫耳墨斯之杖",  "W","UR","E","赫耳墨斯", 6,"atk","",  94204},
    {"EQ_G_E_UR", "赫耳墨斯手套",  "G","UR","E","赫耳墨斯", 4,"atk","",  94213},
    {"EQ_C_E_UR", "赫耳墨斯之袍",  "C","UR","E","赫耳墨斯",30,"hp", "",  94224},
    {"EQ_S_E_UR", "赫耳墨斯之靴",  "S","UR","E","赫耳墨斯",20,"hp", "",  94233},
    // ── 稻荷神套裝 (F) ───────────────────────────────────────────────────────
    // 稻荷神的寶庫專屬（不進一般池／星星池／其他專屬池），只有 UR 一階
    {"EQ_W_F_UR", "稻荷神之御幣",  "W","UR","F","稻荷神", 6,"atk","",  94304},
    {"EQ_G_F_UR", "稻荷神手套",    "G","UR","F","稻荷神", 4,"atk","",  94313},
    {"EQ_C_F_UR", "稻荷神之袍",    "C","UR","F","稻荷神",30,"hp", "",  94324},
    {"EQ_S_F_UR", "稻荷神之木屐",  "S","UR","F","稻荷神",20,"hp", "",  94333},
    // ── 靈魂寶珠 (K) ─────────────────────────────────────────────────────────
    // 可抽取
    {"EQ_K_UR",    "無名女神的寶珠",  "K","UR","","", 5,"def",  "", 94001},
    {"EQ_K_SPEED", "迅捷狼王的寶珠", "K","UR","","", 0,"spd",  "", 94002},
    {"EQ_K_ATHENA","雅典娜的寶珠",   "K","UR","","", 8,"regen","", 94003},
    // 合成限定（不可抽取）
    {"EQ_K_BEAR",  "巨山狂熊的寶珠", "K","UR","","", 0,"block","", 94004},
    {"EQ_K_VIKING","維京的寶珠",     "K","UR","","", 0,"cry",  "", 94005},
    {"EQ_K_WARGOD",      "狂怒戰神的寶珠", "K","UR","","",10,"atk",       "", 94006},
    {"EQ_K_LATUS",       "拉圖斯的寶珠",   "K","UR","","", 0,"latus_orb", "", 94007},
    {"EQ_K_DARKDRAGON",  "暗黑龍王的寶珠", "K","UR","","", 0,"dd_orb",    "", 94008},
    {"EQ_K_LIFEGODDESS", "生命女神的寶珠", "K","UR","","", 0,"lifegoddess","", 94009},
    {"EQ_K_HEROHEART",   "俠客之心",       "K","UR","","",40,"crit",       "", 94010}, // 天選之子池限定，不進轉蛋池／星星池
    // 探險掉落限定（不可抽取）：扭曲叢林進度85限定掉落，不進轉蛋池／星星池
    {"EQ_K_SNAKE",       "大蛇丸靈魂寶珠", "K","UR","","", 0,"snake_poison","", 94011},
    // 稻荷神的寶庫限定（不可在其他池抽取）：掉落物有一半的機率 ×2
    {"EQ_K_INARI",       "招財童子的寶珠", "K","UR","","", 0,"inari_orb",   "", 94012},
    // ── 戒指 (R) ─────────────────────────────────────────────────────────────
    // 掉落限定（不可抽取）：組隊遠征王級怪物限定掉落，不進轉蛋池／星星池
    {"EQ_R_CLOCK",       "鐘錶戒",         "R","UR","","", 0,"clock_ring", "", 94401}, // 拉圖斯 2% 掉落
    {"EQ_R_DRAGONBLOOD", "龍血戒",         "R","UR","","", 0,"dragon_ring","", 94402}, // 暗黑龍王 2% 掉落
    // ── 神名解放：真名版靈魂寶珠 ─────────────────────────────────────────────
    // 神名解放限定（不可抽取）：只能用原版寶珠 ×1 ＋ 神諭殘片 ×20 解放取得，不進轉蛋池／星星池／裝備圖鑑
    {"EQ_K_UR_TRUE",          "秩序女神緹米斯的寶珠", "K","UR","","", 8,"def",              "", 94501},
    {"EQ_K_SPEED_TRUE",       "狼王加爾姆的寶珠",     "K","UR","","", 0,"spd_true",         "", 94502},
    {"EQ_K_WARGOD_TRUE",      "戰神瑪爾斯的寶珠",     "K","UR","","",16,"atk",              "", 94503},
    {"EQ_K_LIFEGODDESS_TRUE", "生命女神蓋亞的寶珠",   "K","UR","","", 0,"lifegoddess_true", "", 94504},
    {"EQ_K_HEROHEART_TRUE",   "劍聖孤鴻的俠客之心",   "K","UR","","",55,"crit",             "", 94505},
    {"EQ_K_VIKING_TRUE",      "維京王拉格納的寶珠",   "K","UR","","", 0,"cry_true",         "", 94506},
    {"EQ_K_BEAR_TRUE",        "熊王貝奧武夫的寶珠",   "K","UR","","", 0,"block_true",       "", 94507},
};

static const GachaItem* find_gacha_item(const std::string& key) {
    for (auto& gi : GACHA_ITEMS) if (gi.key == key) return &gi;
    return nullptr;
}

static const GachaItem* find_gacha_item_by_id(int id) {
    if (!id) return nullptr;
    for (auto& gi : GACHA_ITEMS) if (gi.item_id == id) return &gi;
    return nullptr;
}

// 稻荷神的寶庫專屬：稻荷神套裝＋招財童子的寶珠，其他轉蛋池一律不出
static bool gacha_inari_exclusive(const GachaItem& gi) {
    return gi.set_tag == "F" || gi.key == "EQ_K_INARI";
}

// ─── Rarity helpers ───────────────────────────────────────────────────────────

static uint32_t rarity_color(const std::string& r) {
    if (r == "UR") return 0xFFD700;
    if (r == "SR") return 0x9B59B6;
    if (r == "R")  return 0x3498DB;
    return 0x95A5A6; // C
}

static std::string rarity_label(const std::string& r) {
    if (r == "UR") return "✨UR";
    if (r == "SR") return "💜SR";
    if (r == "R")  return "🔵R";
    return "⬜C";
}

static std::string slot_label(const std::string& s) {
    if (s == "W") return "⚔️ 武器";
    if (s == "G") return "🧤 手套";
    if (s == "C") return "👘 套服";
    if (s == "S") return "👟 鞋子";
    if (s == "K") return "💎 靈魂寶珠";
    if (s == "R") return "💍 戒指";
    return s;
}

static std::string stat_label(const GachaItem& gi) {
    if (gi.stat_type == "atk")   return "⚔️ +" + std::to_string(gi.stat_val) + " 攻擊力";
    if (gi.stat_type == "hp")    return "❤️ +" + std::to_string(gi.stat_val) + " 生命值";
    if (gi.stat_type == "crit")  return "🗡️ 爆擊率 +" + std::to_string(gi.stat_val) + "%（爆擊造成雙倍傷害）";
    if (gi.stat_type == "def") {
        if (gi.key == "EQ_K_UR") return "🛡️ 單人自身+5防禦；組隊全體+2防禦";
        if (gi.key == "EQ_K_UR_TRUE") return "🛡️ 【神名解放】單人自身+8防禦；組隊全體+4防禦";
        return "🛡️ +" + std::to_string(gi.stat_val) + " 防禦力";
    }
    if (gi.stat_type == "spd")   return "⚡ 單人必定先手；組隊：40%機率多行動一回合";
    if (gi.stat_type == "regen") return "💚 單人：30%機率自身恢復 +8 HP；組隊：20%機率全體恢復 +5 HP";
    if (gi.stat_type == "block") return "🛡️ 單人：防禦降低怪物下兩次攻擊60%；組隊：防禦降低範圍攻擊傷害20%／集中攻擊傷害50%";
    if (gi.stat_type == "cry")      return "🔥 被動狂暴：HP≤50% 傷害×1.4，HP≤25% 傷害×1.7";
    if (gi.stat_type == "latus_orb") return "🔶 HP≤20% 時回復至 50%（每場一次）";
    if (gi.stat_type == "dd_orb")    return "🌑 攻擊後回復造成傷害的 1/10（最多 10 HP）";
    if (gi.stat_type == "inari_orb") return "🎎 使掉落物有一半的機率 ×2";
    if (gi.stat_type == "snake_poison") return "🐍 攻擊命中時附加劇毒（每回合 10% 自身攻擊力，持續 5 回合，重新命中直接覆蓋不疊加）";
    if (gi.stat_type == "lifegoddess") return "💗 主動技能（放棄該回合攻擊）：單人回復自身20%最大HP，每場最多3次；組隊回復全體存活隊友各20%最大HP，每場限1次";
    if (gi.stat_type == "clock_ring")  return "⏰ 組隊：受到致命傷時全滿血復活、攻擊力減半（每場限1次）；單人：受到致命傷戰敗時不會受傷";
    if (gi.stat_type == "dragon_ring") return "🩸 一進入戰鬥即持續狂暴：攻擊力+100%，受到傷害+50%";
    if (gi.stat_type == "spd_true")    return "⚡ 【神名解放】單人必定先手；組隊：55%機率多行動一回合";
    if (gi.stat_type == "lifegoddess_true") return "💗 【神名解放】主動技能（放棄該回合攻擊）：單人回復自身25%最大HP，每場最多4次；組隊回復全體存活隊友各25%最大HP，每場限1次";
    if (gi.stat_type == "cry_true")    return "🔥 【神名解放】被動狂暴：HP≤50% 傷害×1.6，HP≤25% 傷害×2.0";
    if (gi.stat_type == "block_true")  return "🛡️ 【神名解放】單人：防禦降低怪物下兩次攻擊75%；組隊：防禦降低範圍攻擊傷害30%／集中攻擊傷害65%";
    return "";
}

// ─── Gacha pity persistence ──────────────────────────────────────────────────

static void load_gacha_pity() {
    std::ifstream f("gacha_pity.json");
    if (!f) return;
    nlohmann::json j; f >> j;
    std::lock_guard<std::mutex> lk(data_mutex);
    for (auto& [k, v] : j.items())
        gacha_pity_data[std::stoull(k)] = v.get<int>();
}

static void save_gacha_pity() {
    nlohmann::json j;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [uid, cnt] : gacha_pity_data)
            j[std::to_string(uid)] = cnt;
    }
    atomic_write("gacha_pity.json", j.dump(2));
}

// 俠客之路池保底計數器（獨立於一般池計算）
static void load_gacha_hero_pity() {
    std::ifstream f("gacha_hero_pity.json");
    if (!f) return;
    nlohmann::json j; f >> j;
    std::lock_guard<std::mutex> lk(data_mutex);
    for (auto& [k, v] : j.items())
        gacha_hero_pity_data[std::stoull(k)] = v.get<int>();
}

static void save_gacha_hero_pity() {
    nlohmann::json j;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [uid, cnt] : gacha_hero_pity_data)
            j[std::to_string(uid)] = cnt;
    }
    atomic_write("gacha_hero_pity.json", j.dump(2));
}

// 稻荷神的寶庫保底計數器（獨立計算）
static void load_gacha_inari_pity() {
    std::ifstream f("gacha_inari_pity.json");
    if (!f) return;
    nlohmann::json j; f >> j;
    std::lock_guard<std::mutex> lk(data_mutex);
    for (auto& [k, v] : j.items())
        gacha_inari_pity_data[std::stoull(k)] = v.get<int>();
}
static void save_gacha_inari_pity() {
    nlohmann::json j;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [uid, cnt] : gacha_inari_pity_data)
            j[std::to_string(uid)] = cnt;
    }
    atomic_write("gacha_inari_pity.json", j.dump(2));
}

// 天選之子保底計數器（尚未開放，先建好機制，開放前只是按鈕disabled，內容跟俠客之路一樣待微調）
static void load_gacha_mystery_pity() {
    std::ifstream f("gacha_mystery_pity.json");
    if (!f) return;
    nlohmann::json j; f >> j;
    std::lock_guard<std::mutex> lk(data_mutex);
    for (auto& [k, v] : j.items())
        gacha_mystery_pity_data[std::stoull(k)] = v.get<int>();
}

static void save_gacha_mystery_pity() {
    nlohmann::json j;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [uid, cnt] : gacha_mystery_pity_data)
            j[std::to_string(uid)] = cnt;
    }
    atomic_write("gacha_mystery_pity.json", j.dump(2));
}

// ─── Persistence ─────────────────────────────────────────────────────────────

static const std::string EQUIPPED_FILE   = "equipped.json";
static const std::string HUNT_CLEAR_FILE = "hunt_clear.json";

static void save_equipped() {
    nlohmann::json j;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [uid, eq] : equipped_data) {
            j[std::to_string((uint64_t)uid)] = {
                {"weapon",  eq.weapon},  {"glove",   eq.glove},
                {"clothes", eq.clothes}, {"shoes",   eq.shoes},
                {"orb",     eq.orb},     {"ring",    eq.ring}
            };
        }
    }
    std::lock_guard<std::mutex> io_lk(io_mutex);
    atomic_write(EQUIPPED_FILE, j.dump(2));
}

static void load_equipped() {
    std::ifstream f(EQUIPPED_FILE);
    if (!f.is_open()) return;
    try {
        nlohmann::json j; f >> j;
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [k, v] : j.items()) {
            dpp::snowflake uid(std::stoull(k));
            auto& eq = equipped_data[uid];
            eq.weapon  = v.value("weapon",  "");
            eq.glove   = v.value("glove",   "");
            eq.clothes = v.value("clothes", "");
            eq.shoes   = v.value("shoes",   "");
            eq.orb     = v.value("orb",     "");
            eq.ring    = v.value("ring",    "");
        }
    } catch (...) {}
}

static void save_hunt_clear() {
    nlohmann::json j;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [uid, clears] : hunt_clear_data) {
            nlohmann::json arr = nlohmann::json::array();
            for (auto& mk : clears) arr.push_back(mk);
            j[std::to_string((uint64_t)uid)] = arr;
        }
    }
    std::lock_guard<std::mutex> io_lk(io_mutex);
    atomic_write(HUNT_CLEAR_FILE, j.dump(2));
}

static void load_hunt_clear() {
    std::ifstream f(HUNT_CLEAR_FILE);
    if (!f.is_open()) return;
    try {
        nlohmann::json j; f >> j;
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [k, v] : j.items()) {
            dpp::snowflake uid(std::stoull(k));
            for (auto& mk : v) hunt_clear_data[uid].insert(mk.get<std::string>());
        }
    } catch (...) {}
}

// ─── Pet stats (base + equipment) ────────────────────────────────────────────

struct PetStats {
    int hp = 0; int atk = 0; int def = 0; int crit_pct = 0;
    // 赫耳墨斯套裝：攻擊力固定打折（不論是否觸發雙擊）＋機率攻擊兩下＋爆擊傷害加成
    int hermes_atk_pct     = 100; // 100=無套裝效果；2/4件皆為60（-40%）
    int hermes_double_pct  = 0;   // 攻擊兩下的機率：2件50、4件100
    int hermes_crit_dmg_pct = 0;  // 爆擊傷害加成：2件+10、4件+25（疊加在基礎200%爆擊倍率上）
};

// Count set pieces from equipped items (W/G/C/S slots only; K and R have no set)
static std::map<std::string,int> calc_set_count(const PlayerEquipment& eq) {
    std::map<std::string,int> cnt;
    for (auto& key : {eq.weapon, eq.glove, eq.clothes, eq.shoes}) {
        if (key.empty()) continue;
        auto* gi = find_gacha_item(key);
        if (gi && !gi->set_tag.empty()) cnt[gi->set_tag]++;
    }
    return cnt;
}

static PetStats calc_pet_stats(dpp::snowflake uid, const Pet& pet) {
    if (pet.stage == 0) return {};
    PetStats s;
    if      (pet.stage == 1) { s.hp = 50;  s.atk = 10; }
    else if (pet.stage == 2) { s.hp = 75;  s.atk = 15; }
    else                     { s.hp = 100; s.atk = 20; }

    PlayerEquipment eq;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        auto it = equipped_data.find(uid);
        if (it != equipped_data.end()) eq = it->second;
    }
    // Individual item stats
    auto apply = [&](const std::string& key) {
        if (key.empty()) return;
        auto* gi = find_gacha_item(key);
        if (!gi) return;
        if (gi->stat_type == "atk")  s.atk += gi->stat_val;
        if (gi->stat_type == "hp")   s.hp  += gi->stat_val;
        if (gi->stat_type == "def")  s.def += gi->stat_val;
        if (gi->stat_type == "crit") s.crit_pct += gi->stat_val;
    };
    apply(eq.weapon); apply(eq.glove); apply(eq.clothes);
    apply(eq.shoes);  apply(eq.orb);  apply(eq.ring);

    // Set bonuses
    auto sc = calc_set_count(eq);
    int a = sc.count("A") ? sc["A"] : 0;
    int b = sc.count("B") ? sc["B"] : 0;
    int c = sc.count("C") ? sc["C"] : 0;
    int d = sc.count("D") ? sc["D"] : 0;
    int e = sc.count("E") ? sc["E"] : 0;
    // 堅韌 (A): 2件 → +2 DEF; 4件 → +5 DEF（不累積）
    if (a >= 4) s.def += 5;
    else if (a >= 2) s.def += 2;
    // 生命 (B): 2件 → +10 HP; 4件 → +25 HP（不累積）
    if (b >= 4) s.hp += 25;
    else if (b >= 2) s.hp += 10;
    // 衝鋒 (C): 2件 → +2 ATK; 4件 → +5 ATK（不累積）
    if (c >= 4) s.atk += 5;
    else if (c >= 2) s.atk += 2;
    // 江湖 (D): 2件 → 8% 爆擊率（爆擊造成雙倍傷害）; 4件 → 20% 爆擊率（不累積）
    if (d >= 4) s.crit_pct += 20;
    else if (d >= 2) s.crit_pct += 8;
    // 赫耳墨斯 (E): 攻擊力固定-40%（不論是否觸發雙擊）；2件→50%機率攻擊兩下+爆擊傷害+10%；
    //              4件→必定攻擊兩下+爆擊傷害+25%（不累積）
    if (e >= 4) { s.hermes_atk_pct = 60; s.hermes_double_pct = 100; s.hermes_crit_dmg_pct = 25; }
    else if (e >= 2) { s.hermes_atk_pct = 60; s.hermes_double_pct = 50; s.hermes_crit_dmg_pct = 10; }

    return s;
}

// ─── 稻荷神：套裝額外戰利品＋招財童子的寶珠 ─────────────────────────────────────
// 套裝 F：2件 50% / 4件 100% 機率在狩獵／王團／龍王獲得一份額外戰利品；
// 招財童子的寶珠（EQ_K_INARI）：每項掉落物各有一半機率數量 ×2。
struct InariPerks { int extra_pct = 0; bool dbl = false; };
// 呼叫前必須持有 data_mutex
static InariPerks inari_perks_locked(dpp::snowflake uid) {
    InariPerks p;
    auto it = equipped_data.find(uid);
    if (it == equipped_data.end()) return p;
    auto sc = calc_set_count(it->second);
    int f = sc.count("F") ? sc["F"] : 0;
    p.extra_pct = f >= 4 ? 100 : f >= 2 ? 50 : 0;
    p.dbl = (it->second.orb == "EQ_K_INARI");
    return p;
}
static InariPerks inari_perks(dpp::snowflake uid) {
    std::lock_guard<std::mutex> lk(data_mutex);
    return inari_perks_locked(uid);
}

// ─── Gacha pull RNG ───────────────────────────────────────────────────────────

static std::mt19937& gacha_rng() {
    static std::mt19937 g(std::random_device{}());
    return g;
}

static const GachaItem& gacha_pull_one(bool star_pool) {
    // 合成限定寶珠：不進入抽取池
    static const std::set<std::string> NOT_GACHABLE = {"EQ_K_BEAR","EQ_K_VIKING","EQ_K_WARGOD","EQ_K_LATUS","EQ_K_DARKDRAGON","EQ_K_LIFEGODDESS","EQ_K_HEROHEART","EQ_K_SNAKE","EQ_W_D_UR","EQ_G_D_UR","EQ_C_D_UR","EQ_S_D_UR","EQ_W_E_UR","EQ_G_E_UR","EQ_C_E_UR","EQ_S_E_UR","EQ_R_CLOCK","EQ_R_DRAGONBLOOD","EQ_K_UR_TRUE","EQ_K_SPEED_TRUE","EQ_K_WARGOD_TRUE","EQ_K_LIFEGODDESS_TRUE","EQ_K_HEROHEART_TRUE","EQ_K_VIKING_TRUE","EQ_K_BEAR_TRUE"};
    static std::vector<const GachaItem*> pool_C, pool_R, pool_SR, pool_UR_eq, pool_UR_orb;
    static bool pools_built = false;
    if (!pools_built) {
        for (auto& gi : GACHA_ITEMS) {
            if (NOT_GACHABLE.count(gi.key) || gacha_inari_exclusive(gi)) continue;
            if      (gi.rarity == "C")  pool_C.push_back(&gi);
            else if (gi.rarity == "R")  pool_R.push_back(&gi);
            else if (gi.rarity == "SR") pool_SR.push_back(&gi);
            else if (gi.rarity == "UR") {
                if (gi.slot == "K") pool_UR_orb.push_back(&gi); // 寶珠
                else                pool_UR_eq.push_back(&gi);  // 一般裝備
            }
        }
        pools_built = true;
    }

    // 從 UR 子池抽取：10% 機率抽寶珠，90% 機率抽裝備
    auto pick_ur = [&]() -> const std::vector<const GachaItem*>* {
        int orb_roll = std::uniform_int_distribution<int>(1,10)(gacha_rng());
        return (orb_roll == 1 && !pool_UR_orb.empty()) ? &pool_UR_orb : &pool_UR_eq;
    };

    int roll = std::uniform_int_distribution<int>(1, 100)(gacha_rng());
    const std::vector<const GachaItem*>* pool = nullptr;

    if (star_pool) {
        // SR 80%，UR 20%（其中寶珠 10% = 整體 2%）
        pool = (roll <= 80) ? &pool_SR : pick_ur();
    } else {
        // C 69%，R 20%，SR 10%，UR 1%（其中寶珠 10% = 整體 0.1%）
        if      (roll <= 69) pool = &pool_C;
        else if (roll <= 89) pool = &pool_R;
        else if (roll <= 99) pool = &pool_SR;
        else                 pool = pick_ur();
    }

    int idx = std::uniform_int_distribution<int>(0, (int)pool->size()-1)(gacha_rng());
    return *(*pool)[idx];
}

// 保底 UR：從所有可抽 UR 裝備＋寶珠中隨機一個
static const GachaItem& gacha_pull_ur_pity() {
    static const std::set<std::string> NOT_GACHABLE = {"EQ_K_BEAR","EQ_K_VIKING","EQ_K_WARGOD","EQ_K_LATUS","EQ_K_DARKDRAGON","EQ_K_LIFEGODDESS","EQ_K_HEROHEART","EQ_K_SNAKE","EQ_W_D_UR","EQ_G_D_UR","EQ_C_D_UR","EQ_S_D_UR","EQ_W_E_UR","EQ_G_E_UR","EQ_C_E_UR","EQ_S_E_UR","EQ_R_CLOCK","EQ_R_DRAGONBLOOD","EQ_K_UR_TRUE","EQ_K_SPEED_TRUE","EQ_K_WARGOD_TRUE","EQ_K_LIFEGODDESS_TRUE","EQ_K_HEROHEART_TRUE","EQ_K_VIKING_TRUE","EQ_K_BEAR_TRUE"};
    static std::vector<const GachaItem*> pool_UR_all;
    static bool built = false;
    if (!built) {
        for (auto& gi : GACHA_ITEMS)
            if (gi.rarity == "UR" && !NOT_GACHABLE.count(gi.key) && !gacha_inari_exclusive(gi))
                pool_UR_all.push_back(&gi);
        built = true;
    }
    int idx2 = std::uniform_int_distribution<int>(0, (int)pool_UR_all.size()-1)(gacha_rng());
    return *pool_UR_all[idx2];
}

// ─── 俠客之路：專屬池，UR 格內保留給江湖套裝＋生命女神寶珠 ──────────────────
// C 68% / R 20% / SR 10% / UR 2%
// UR 內：江湖套裝(4件) 各17.5%（合計70%＝總池1.4%）／生命女神寶珠 10%（總池0.2%）／
//        其餘一般UR 20%（總池0.4%，寶珠10%／裝備90%比照一般池）
static const GachaItem& gacha_pull_hero() {
    static const std::set<std::string> CRAFT_ONLY = {"EQ_K_BEAR","EQ_K_VIKING","EQ_K_WARGOD","EQ_K_LATUS","EQ_K_DARKDRAGON"};
    static std::vector<const GachaItem*> pool_C, pool_R, pool_SR, pool_UR_eq, pool_UR_orb, pool_D;
    static const GachaItem* lifegoddess_gi = nullptr;
    static bool built = false;
    if (!built) {
        for (auto& gi : GACHA_ITEMS) {
            if (gi.set_tag == "D") { pool_D.push_back(&gi); continue; }
            if (gi.key == "EQ_K_LIFEGODDESS") { lifegoddess_gi = &gi; continue; }
            if (gi.set_tag == "E") continue; // 天選之子套裝改回專屬，俠客之路不出
            if (gi.key == "EQ_K_HEROHEART") continue; // 俠客之心同理，俠客之路不出
            if (gi.slot == "R") continue; // 戒指為組隊王怪掉落限定，不進任何轉蛋池
            if (gi.key.size() > 5 && gi.key.compare(gi.key.size()-5, 5, "_TRUE") == 0) continue; // 神名解放限定，不進任何轉蛋池
            if (CRAFT_ONLY.count(gi.key) || gacha_inari_exclusive(gi)) continue;
            if      (gi.rarity == "C")  pool_C.push_back(&gi);
            else if (gi.rarity == "R")  pool_R.push_back(&gi);
            else if (gi.rarity == "SR") pool_SR.push_back(&gi);
            else if (gi.rarity == "UR") {
                if (gi.slot == "K") pool_UR_orb.push_back(&gi);
                else                pool_UR_eq.push_back(&gi);
            }
        }
        built = true;
    }

    int roll = std::uniform_int_distribution<int>(1, 10000)(gacha_rng()); // basis points（萬分位）
    if (roll <= 6800) return *pool_C[std::uniform_int_distribution<int>(0, (int)pool_C.size()-1)(gacha_rng())];
    if (roll <= 8800) return *pool_R[std::uniform_int_distribution<int>(0, (int)pool_R.size()-1)(gacha_rng())];
    if (roll <= 9800) return *pool_SR[std::uniform_int_distribution<int>(0, (int)pool_SR.size()-1)(gacha_rng())];

    // UR 格（roll 9801-10000，2%）：內部再抽一次決定落點
    int sub = std::uniform_int_distribution<int>(1, 10000)(gacha_rng());
    if (sub <= 7000 && pool_D.size() >= 4) {
        int didx = (sub - 1) / 1750; // 0~3，各1750（17.5%）
        return *pool_D[std::min(didx, (int)pool_D.size()-1)];
    }
    if (sub <= 8000 && lifegoddess_gi) return *lifegoddess_gi;
    // 其餘 20%：一般UR池，寶珠10%／裝備90%
    int orb_roll = std::uniform_int_distribution<int>(1, 10)(gacha_rng());
    if (orb_roll == 1 && !pool_UR_orb.empty())
        return *pool_UR_orb[std::uniform_int_distribution<int>(0, (int)pool_UR_orb.size()-1)(gacha_rng())];
    return *pool_UR_eq[std::uniform_int_distribution<int>(0, (int)pool_UR_eq.size()-1)(gacha_rng())];
}

// 保底 UR（俠客之路專屬，獨立於一般池計算）：每 200 抽必出一個 UR，
// 落點機率沿用該池 UR 格內部比例（江湖套裝70%／生命女神寶珠10%／一般UR20%）
static const GachaItem& gacha_pull_hero_ur_pity() {
    static const std::set<std::string> CRAFT_ONLY = {"EQ_K_BEAR","EQ_K_VIKING","EQ_K_WARGOD","EQ_K_LATUS","EQ_K_DARKDRAGON"};
    static std::vector<const GachaItem*> pool_UR_eq2, pool_UR_orb2, pool_D2;
    static const GachaItem* lifegoddess_gi2 = nullptr;
    static bool built2 = false;
    if (!built2) {
        for (auto& gi : GACHA_ITEMS) {
            if (gi.set_tag == "D") { pool_D2.push_back(&gi); continue; }
            if (gi.key == "EQ_K_LIFEGODDESS") { lifegoddess_gi2 = &gi; continue; }
            if (gi.set_tag == "E") continue; // 天選之子套裝改回專屬，俠客之路不出
            if (gi.key == "EQ_K_HEROHEART") continue; // 俠客之心同理，俠客之路不出
            if (gi.slot == "R") continue; // 戒指為組隊王怪掉落限定，不進任何轉蛋池
            if (gi.key.size() > 5 && gi.key.compare(gi.key.size()-5, 5, "_TRUE") == 0) continue; // 神名解放限定，不進任何轉蛋池
            if (CRAFT_ONLY.count(gi.key) || gacha_inari_exclusive(gi)) continue;
            if (gi.rarity == "UR") {
                if (gi.slot == "K") pool_UR_orb2.push_back(&gi);
                else                pool_UR_eq2.push_back(&gi);
            }
        }
        built2 = true;
    }
    int sub = std::uniform_int_distribution<int>(1, 10000)(gacha_rng());
    if (sub <= 7000 && pool_D2.size() >= 4) {
        int didx = (sub - 1) / 1750;
        return *pool_D2[std::min(didx, (int)pool_D2.size()-1)];
    }
    if (sub <= 8000 && lifegoddess_gi2) return *lifegoddess_gi2;
    int orb_roll = std::uniform_int_distribution<int>(1, 10)(gacha_rng());
    if (orb_roll == 1 && !pool_UR_orb2.empty())
        return *pool_UR_orb2[std::uniform_int_distribution<int>(0, (int)pool_UR_orb2.size()-1)(gacha_rng())];
    return *pool_UR_eq2[std::uniform_int_distribution<int>(0, (int)pool_UR_eq2.size()-1)(gacha_rng())];
}

// ─── 天選之子：尚未開放，先做好完整機制（含保底）。UR 格內：俠客之心（爆擊率+40%的寶珠）
//     取代生命女神寶珠，其餘份額平分給池子限定的赫耳墨斯套裝（4件UR裝備）。
//     江湖套裝改回只出現在俠客之路，天選之子不再出江湖套裝 ─────────────────────
// UR 內部：赫耳墨斯套裝 各18.75%（合計75%＝總池1.5%）／俠客之心 5%（總池0.1%）／
//         其餘一般UR 20%（總池0.4%，寶珠10%／裝備90%比照一般池）
static const GachaItem& gacha_pull_mystery() {
    static const std::set<std::string> CRAFT_ONLY = {"EQ_K_BEAR","EQ_K_VIKING","EQ_K_WARGOD","EQ_K_LATUS","EQ_K_DARKDRAGON"};
    static std::vector<const GachaItem*> pool_C, pool_R, pool_SR, pool_UR_eq, pool_UR_orb, pool_E;
    static const GachaItem* heroheart_gi = nullptr;
    static bool built = false;
    if (!built) {
        for (auto& gi : GACHA_ITEMS) {
            if (gi.set_tag == "E") { pool_E.push_back(&gi); continue; }
            if (gi.key == "EQ_K_HEROHEART") { heroheart_gi = &gi; continue; }
            if (gi.set_tag == "D") continue; // 江湖套裝改回俠客之路專屬，天選之子不出
            if (gi.key == "EQ_K_LIFEGODDESS") continue; // 不在天選之子池出現，改由俠客之心佔用該格
            if (gi.slot == "R") continue; // 戒指為組隊王怪掉落限定，不進任何轉蛋池
            if (gi.key.size() > 5 && gi.key.compare(gi.key.size()-5, 5, "_TRUE") == 0) continue; // 神名解放限定，不進任何轉蛋池
            if (CRAFT_ONLY.count(gi.key) || gacha_inari_exclusive(gi)) continue;
            if      (gi.rarity == "C")  pool_C.push_back(&gi);
            else if (gi.rarity == "R")  pool_R.push_back(&gi);
            else if (gi.rarity == "SR") pool_SR.push_back(&gi);
            else if (gi.rarity == "UR") {
                if (gi.slot == "K") pool_UR_orb.push_back(&gi);
                else                pool_UR_eq.push_back(&gi);
            }
        }
        built = true;
    }

    int roll = std::uniform_int_distribution<int>(1, 10000)(gacha_rng());
    if (roll <= 6800) return *pool_C[std::uniform_int_distribution<int>(0, (int)pool_C.size()-1)(gacha_rng())];
    if (roll <= 8800) return *pool_R[std::uniform_int_distribution<int>(0, (int)pool_R.size()-1)(gacha_rng())];
    if (roll <= 9800) return *pool_SR[std::uniform_int_distribution<int>(0, (int)pool_SR.size()-1)(gacha_rng())];

    int sub = std::uniform_int_distribution<int>(1, 10000)(gacha_rng());
    if (sub <= 7500 && pool_E.size() >= 4) {
        int didx = (sub - 1) / 1875; // 0~3，各1875（18.75%）
        return *pool_E[std::min(didx, (int)pool_E.size()-1)];
    }
    if (sub <= 8000 && heroheart_gi) return *heroheart_gi;
    int orb_roll = std::uniform_int_distribution<int>(1, 10)(gacha_rng());
    if (orb_roll == 1 && !pool_UR_orb.empty())
        return *pool_UR_orb[std::uniform_int_distribution<int>(0, (int)pool_UR_orb.size()-1)(gacha_rng())];
    return *pool_UR_eq[std::uniform_int_distribution<int>(0, (int)pool_UR_eq.size()-1)(gacha_rng())];
}

static const GachaItem& gacha_pull_mystery_ur_pity() {
    static const std::set<std::string> CRAFT_ONLY = {"EQ_K_BEAR","EQ_K_VIKING","EQ_K_WARGOD","EQ_K_LATUS","EQ_K_DARKDRAGON"};
    static std::vector<const GachaItem*> pool_UR_eq2, pool_UR_orb2, pool_E2;
    static const GachaItem* heroheart_gi2 = nullptr;
    static bool built2 = false;
    if (!built2) {
        for (auto& gi : GACHA_ITEMS) {
            if (gi.set_tag == "E") { pool_E2.push_back(&gi); continue; }
            if (gi.key == "EQ_K_HEROHEART") { heroheart_gi2 = &gi; continue; }
            if (gi.set_tag == "D") continue;
            if (gi.key == "EQ_K_LIFEGODDESS") continue;
            if (gi.slot == "R") continue; // 戒指為組隊王怪掉落限定，不進任何轉蛋池
            if (gi.key.size() > 5 && gi.key.compare(gi.key.size()-5, 5, "_TRUE") == 0) continue; // 神名解放限定，不進任何轉蛋池
            if (CRAFT_ONLY.count(gi.key) || gacha_inari_exclusive(gi)) continue;
            if (gi.rarity == "UR") {
                if (gi.slot == "K") pool_UR_orb2.push_back(&gi);
                else                pool_UR_eq2.push_back(&gi);
            }
        }
        built2 = true;
    }
    int sub = std::uniform_int_distribution<int>(1, 10000)(gacha_rng());
    if (sub <= 7500 && pool_E2.size() >= 4) {
        int didx = (sub - 1) / 1875;
        return *pool_E2[std::min(didx, (int)pool_E2.size()-1)];
    }
    if (sub <= 8000 && heroheart_gi2) return *heroheart_gi2;
    int orb_roll = std::uniform_int_distribution<int>(1, 10)(gacha_rng());
    if (orb_roll == 1 && !pool_UR_orb2.empty())
        return *pool_UR_orb2[std::uniform_int_distribution<int>(0, (int)pool_UR_orb2.size()-1)(gacha_rng())];
    return *pool_UR_eq2[std::uniform_int_distribution<int>(0, (int)pool_UR_eq2.size()-1)(gacha_rng())];
}

// ─── 稻荷神的寶庫：C 68% / R 20% / SR 10% / UR 2%（機率比照天選之子）──────────────
// UR 內：稻荷神套裝 各18.75%（合計75%＝總池1.5%）／招財童子的寶珠 5%（總池0.1%）／
//        其餘一般UR 20%（總池0.4%，寶珠10%／裝備90%）。
// 一般物品只從堅韌／生命／衝鋒套裝與可抽取寶珠（無名女神／迅捷狼王／雅典娜）裡出。
static bool inari_pool_generic_ok(const GachaItem& gi) {
    if (gi.slot == "K") return gi.key == "EQ_K_UR" || gi.key == "EQ_K_SPEED" || gi.key == "EQ_K_ATHENA";
    return gi.set_tag == "A" || gi.set_tag == "B" || gi.set_tag == "C";
}
struct InariPool {
    std::vector<const GachaItem*> C, R, SR, UR_eq, UR_orb, F;
    const GachaItem* orb = nullptr;
};
static const InariPool& inari_pool() {
    static InariPool p;
    static bool built = false;
    if (!built) {
        for (auto& gi : GACHA_ITEMS) {
            if (gi.set_tag == "F") { p.F.push_back(&gi); continue; }
            if (gi.key == "EQ_K_INARI") { p.orb = &gi; continue; }
            if (!inari_pool_generic_ok(gi)) continue;
            if      (gi.rarity == "C")  p.C.push_back(&gi);
            else if (gi.rarity == "R")  p.R.push_back(&gi);
            else if (gi.rarity == "SR") p.SR.push_back(&gi);
            else if (gi.rarity == "UR") { if (gi.slot == "K") p.UR_orb.push_back(&gi); else p.UR_eq.push_back(&gi); }
        }
        built = true;
    }
    return p;
}
static const GachaItem& inari_pick_ur() {
    const InariPool& p = inari_pool();
    int sub = std::uniform_int_distribution<int>(1, 10000)(gacha_rng());
    if (sub <= 7500 && p.F.size() >= 4) return *p.F[std::min((sub - 1) / 1875, (int)p.F.size()-1)];
    if (sub <= 8000 && p.orb) return *p.orb;
    int orb_roll = std::uniform_int_distribution<int>(1, 10)(gacha_rng());
    if (orb_roll == 1 && !p.UR_orb.empty())
        return *p.UR_orb[std::uniform_int_distribution<int>(0, (int)p.UR_orb.size()-1)(gacha_rng())];
    return *p.UR_eq[std::uniform_int_distribution<int>(0, (int)p.UR_eq.size()-1)(gacha_rng())];
}
static const GachaItem& gacha_pull_inari() {
    const InariPool& p = inari_pool();
    int roll = std::uniform_int_distribution<int>(1, 10000)(gacha_rng());
    auto pick = [&](const std::vector<const GachaItem*>& v) -> const GachaItem& {
        return *v[std::uniform_int_distribution<int>(0, (int)v.size()-1)(gacha_rng())];
    };
    if (roll <= 6800) return pick(p.C);
    if (roll <= 8800) return pick(p.R);
    if (roll <= 9800) return pick(p.SR);
    return inari_pick_ur();
}
static const GachaItem& gacha_pull_inari_ur_pity() { return inari_pick_ur(); }

// ─── Main gacha lobby message ─────────────────────────────────────────────────

static dpp::message make_gacha_main_msg(dpp::snowflake uid,
                                        const std::string& display_name,
                                        const std::string& avatar_url) {
    std::string uid_s = std::to_string((uint64_t)uid);
    int stars = 0;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        auto it = inventory_data.find(uid);
        if (it != inventory_data.end()) {
            auto sit = it->second.find("star_unknown");
            if (sit != it->second.end()) stars = sit->second;
        }
    }

    dpp::embed e;
    e.set_title("🎰  轉蛋機").set_color(0xF39C12);
    e.set_description("選擇轉蛋池開始抽轉蛋！");
    e.add_field("🎲 一般池",
        "每抽 **50 籌碼**\n機率：⬜C 69% ｜ 🔵R 20% ｜ 💜SR 10% ｜ ✨UR 1%\n"
        "內含武器、手套、套服、鞋子、靈魂寶珠（UR限定）\n🔮 **每 200 抽保底 UR**", false);
    e.add_field("⭐ 群星閃耀之時",
        "每抽 **1 顆星星**（目前持有：" + std::to_string(stars) + " 顆）\n"
        "機率：💜SR 80% ｜ ✨UR 20%", false);
    e.add_field("🦊 稻荷神的寶庫",
        "每抽 **200 籌碼**\n機率：⬜C 68% ｜ 🔵R 20% ｜ 💜SR 10% ｜ ✨UR 2%\n"
        "UR 中：🦊稻荷神套裝 各0.375%（共1.5%）｜ 🎎招財童子的寶珠 0.1% ｜ 其餘一般UR 0.4%\n"
        "🔮 每 **200 抽**保底出 UR（獨立計算，跟一般池分開算）", false);
    e.add_field("🗡️ 俠客之路", "🔒 已關閉", false);
    dpp::embed_footer footer;
    footer.text = "👤 " + display_name;
    if (!avatar_url.empty()) footer.icon_url = avatar_url;
    e.set_footer(footer);

    dpp::message msg; msg.add_embed(e);
    dpp::component row; row.set_type(dpp::cot_action_row);
    auto mk = [&](const std::string& lbl, const std::string& id, dpp::component_style sty, bool disabled = false) {
        dpp::component b;
        b.set_type(dpp::cot_button).set_label(lbl).set_id(id).set_style(sty).set_disabled(disabled);
        row.add_component(b);
    };
    mk("🎲 一般池",       "gacha_banner_normal_" + uid_s, dpp::cos_primary);
    mk("⭐ 群星閃耀之時", "gacha_banner_star_"   + uid_s, dpp::cos_success);
    mk("🦊 稻荷神的寶庫", "gacha_banner_inari_" + uid_s, dpp::cos_danger);
    msg.add_component(row);

    dpp::component row2; row2.set_type(dpp::cot_action_row);
    row2.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🏠 大廳").set_id("lobby_main_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component(row2);
    return msg;
}

// ─── Banner detail + pull message ────────────────────────────────────────────

// pool_type: 0=一般池, 1=群星閃耀之時, 2=俠客之路, 3=天選之子（已關閉）
static dpp::message make_gacha_banner_msg(dpp::snowflake uid, int pool_type,
                                          const std::string& display_name,
                                          const std::string& avatar_url) {
    std::string uid_s = std::to_string((uint64_t)uid);
    int64_t chips = get_chips(uid);
    int stars = 0;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        auto it = inventory_data.find(uid);
        if (it != inventory_data.end()) {
            auto sit = it->second.find("star_unknown");
            if (sit != it->second.end()) stars = sit->second;
        }
    }

    dpp::embed e;
    if (pool_type == 1) {
        e.set_title("⭐  群星閃耀之時").set_color(0xF1C40F);
        e.set_description("高機率獲得稀有裝備！\n機率：💜SR **80%** ｜ ✨UR **20%**");
        e.add_field("⭐ 持有星星", std::to_string(stars) + " 顆", true);
        e.add_field("💰 餘額",     std::to_string(chips) + " 碼", true);
    } else if (pool_type == 2) {
        int hero_pity = 0;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto it = gacha_hero_pity_data.find((uint64_t)uid);
            if (it != gacha_hero_pity_data.end()) hero_pity = it->second;
        }
        e.set_title("🗡️  俠客之路").set_color(0xC0392B);
        e.set_description("機率：⬜C **68%** ｜ 🔵R **20%** ｜ 💜SR **10%** ｜ ✨UR **2%**\n"
                          "✨UR 中：🗡️江湖套裝 各 **0.35%**（合計1.4%）｜ 💗生命女神寶珠 **0.2%** ｜ 其餘一般UR **0.4%**\n"
                          "每 **200 抽**保底出 UR（獨立計算）！");
        e.add_field("💰 餘額",      std::to_string(chips) + " 碼", true);
        e.add_field("🎟️ 1連費用",   "200 碼", true);
        e.add_field("🎟️ 10連費用", "2000 碼", true);
        e.add_field("🔮 保底進度",  std::to_string(hero_pity) + " / 200", true);
    } else if (pool_type == 3) {
        int mystery_pity = 0;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto it = gacha_mystery_pity_data.find((uint64_t)uid);
            if (it != gacha_mystery_pity_data.end()) mystery_pity = it->second;
        }
        e.set_title("🌟  天選之子").set_color(0xE74C3C);
        e.set_description("機率：⬜C **68%** ｜ 🔵R **20%** ｜ 💜SR **10%** ｜ ✨UR **2%**\n"
                          "✨UR 中：⚡赫耳墨斯套裝 各 **0.375%**（合計1.5%）｜ 🗡️俠客之心 **0.1%** ｜ 其餘一般UR **0.4%**\n"
                          "每 **200 抽**保底出 UR（獨立計算）！");
        e.add_field("💰 餘額",      std::to_string(chips) + " 碼", true);
        e.add_field("🎟️ 1連費用",   "200 碼", true);
        e.add_field("🎟️ 10連費用", "2000 碼", true);
        e.add_field("🔮 保底進度",  std::to_string(mystery_pity) + " / 200", true);
    } else if (pool_type == 4) {
        int inari_pity = 0;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto it = gacha_inari_pity_data.find((uint64_t)uid);
            if (it != gacha_inari_pity_data.end()) inari_pity = it->second;
        }
        e.set_title("🦊  稻荷神的寶庫").set_color(0xE67E22);
        e.set_description("機率：⬜C **68%** ｜ 🔵R **20%** ｜ 💜SR **10%** ｜ ✨UR **2%**\n"
                          "✨UR 中：🦊稻荷神套裝 各 **0.375%**（合計1.5%）｜ 🎎招財童子的寶珠 **0.1%** ｜ 其餘一般UR **0.4%**\n"
                          "每 **200 抽**保底出 UR（獨立計算）！");
        e.add_field("💰 餘額",      std::to_string(chips) + " 碼", true);
        e.add_field("🎟️ 1連費用",   "200 碼", true);
        e.add_field("🎟️ 10連費用", "2000 碼", true);
        e.add_field("🔮 保底進度",  std::to_string(inari_pity) + " / 200", true);
    } else {
        int pity = 0;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto it = gacha_pity_data.find((uint64_t)uid);
            if (it != gacha_pity_data.end()) pity = it->second;
        }
        e.set_title("🎲  一般池").set_color(0x3498DB);
        e.set_description("機率：⬜C **69%** ｜ 🔵R **20%** ｜ 💜SR **10%** ｜ ✨UR **1%**\n"
                          "UR 靈魂寶珠僅在 UR 池中出現。\n"
                          "每 **200 抽**保底抽一次 UR！");
        e.add_field("💰 餘額",      std::to_string(chips) + " 碼", true);
        e.add_field("🎟️ 1連費用",   "50 碼", true);
        e.add_field("🎟️ 10連費用", "500 碼", true);
        e.add_field("🔮 保底進度",  std::to_string(pity) + " / 200", true);
    }
    dpp::embed_footer footer;
    footer.text = "👤 " + display_name;
    if (!avatar_url.empty()) footer.icon_url = avatar_url;
    e.set_footer(footer);

    dpp::message msg; msg.add_embed(e);
    dpp::component row; row.set_type(dpp::cot_action_row);
    std::string pfx = pool_type == 1 ? "gacha_star_" : pool_type == 2 ? "gacha_hero_" : pool_type == 3 ? "gacha_mystery_" : pool_type == 4 ? "gacha_inari_" : "gacha_norm_";
    dpp::component_style sty = pool_type == 1 ? dpp::cos_success : (pool_type == 2 || pool_type == 3 || pool_type == 4) ? dpp::cos_danger : dpp::cos_primary;
    auto mk = [&](const std::string& lbl, const std::string& id, bool dis = false) {
        dpp::component b;
        b.set_type(dpp::cot_button).set_label(lbl).set_id(id)
         .set_style(sty)
         .set_disabled(dis);
        row.add_component(b);
    };
    if (pool_type == 1) {
        mk("⭐ 1連（1顆）",  pfx + "1_"  + uid_s, stars < 1);
        mk("⭐ 10連（10顆）",pfx + "10_" + uid_s, stars < 10);
    } else if (pool_type == 2) {
        mk("🗡️ 1連（200碼）",   pfx + "1_"  + uid_s, chips < 200);
        mk("🗡️ 10連（2000碼）",pfx + "10_" + uid_s, chips < 2000);
    } else if (pool_type == 3) {
        mk("🌟 1連（200碼）",   pfx + "1_"  + uid_s, chips < 200);
        mk("🌟 10連（2000碼）",pfx + "10_" + uid_s, chips < 2000);
    } else if (pool_type == 4) {
        mk("🦊 1連（200碼）",   pfx + "1_"  + uid_s, chips < 200);
        mk("🦊 10連（2000碼）",pfx + "10_" + uid_s, chips < 2000);
    } else {
        mk("🎲 1連（50碼）",  pfx + "1_"  + uid_s, chips < 50);
        mk("🎲 10連（500碼）",pfx + "10_" + uid_s, chips < 500);
    }
    dpp::component back;
    back.set_type(dpp::cot_button).set_label("↩ 返回")
        .set_id("gacha_main_" + uid_s).set_style(dpp::cos_secondary);
    row.add_component(back);
    msg.add_component(row);
    return msg;
}

// ─── Pull result message ──────────────────────────────────────────────────────

// pool_type: 0=一般池, 1=群星閃耀之時, 2=俠客之路, 3=天選之子（已關閉）
static dpp::message make_gacha_result_msg(dpp::snowflake uid,
                                          const std::vector<const GachaItem*>& pulls,
                                          int pool_type,
                                          const std::string& display_name,
                                          const std::string& avatar_url,
                                          int pity_after = -1,
                                          bool pity_fired = false) {
    std::string uid_s = std::to_string((uint64_t)uid);

    // Find highest rarity for embed color
    uint32_t color = 0x95A5A6;
    std::string last_img;
    for (auto* gi : pulls) {
        if (gi->rarity == "UR") { color = 0xFFD700; if (!gi->image_url.empty()) last_img = gi->image_url; }
        else if (gi->rarity == "SR" && color != 0xFFD700) { color = 0x9B59B6; if (!gi->image_url.empty()) last_img = gi->image_url; }
        else if (gi->rarity == "R"  && color == 0x95A5A6) color = 0x3498DB;
    }

    dpp::embed e;
    e.set_title("🎰  抽卡結果").set_color(color);
    if (!last_img.empty()) e.set_thumbnail(last_img);

    std::string desc;
    for (auto* gi : pulls)
        desc += rarity_label(gi->rarity) + " **" + gi->name + "** "
             + slot_label(gi->slot) + " " + stat_label(*gi) + "\n";
    e.set_description(desc);

    // Inventory add (locked)
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto* gi : pulls) inventory_data[uid][gi->key]++;
    }

    if (pity_fired)
        e.add_field("🔮 保底觸發！", "恭喜獲得額外 **UR** 裝備！", false);
    if (pity_after >= 0)
        e.add_field("🔮 保底進度", std::to_string(pity_after) + " / 200", true);

    dpp::embed_footer footer;
    footer.text = "👤 " + display_name;
    if (!avatar_url.empty()) footer.icon_url = avatar_url;
    e.set_footer(footer);

    dpp::message msg; msg.add_embed(e);

    // Row 1: 再抽十次 (only after 10-pull) + 返回轉蛋機
    std::string pfx    = pool_type == 1 ? "gacha_star_"        : pool_type == 2 ? "gacha_hero_"        : pool_type == 3 ? "gacha_mystery_"        : pool_type == 4 ? "gacha_inari_"        : "gacha_norm_";
    std::string bpfx   = pool_type == 1 ? "gacha_banner_star_" : pool_type == 2 ? "gacha_banner_hero_"  : pool_type == 3 ? "gacha_banner_mystery_"  : pool_type == 4 ? "gacha_banner_inari_"  : "gacha_banner_normal_";
    dpp::component_style sty = pool_type == 1 ? dpp::cos_success : (pool_type == 2 || pool_type == 3 || pool_type == 4) ? dpp::cos_danger : dpp::cos_primary;
    std::string ten_lbl  = pool_type == 1 ? "⭐ 再抽十次（10顆）" : pool_type == 2 ? "🗡️ 再抽十次（2000碼）" : pool_type == 3 ? "🌟 再抽十次（2000碼）" : pool_type == 4 ? "🦊 再抽十次（2000碼）" : "🎲 再抽十次（500碼）";
    std::string again_lbl= pool_type == 1 ? "⭐ 繼續抽（星星池）" : pool_type == 2 ? "🗡️ 繼續抽（俠客之路）" : pool_type == 3 ? "🌟 繼續抽（天選之子）" : pool_type == 4 ? "🦊 繼續抽（稻荷神的寶庫）" : "🎲 繼續抽（一般池）";
    if (pulls.size() == 10) {
        int64_t chips2 = 0; int stars2 = 0;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            chips2 = chip_data.count(uid) ? chip_data.at(uid).chips : 0;
            if (inventory_data.count(uid) && inventory_data.at(uid).count("star_unknown"))
                stars2 = inventory_data.at(uid).at("star_unknown");
        }
        bool disabled = pool_type == 1 ? (stars2 < 10) : (pool_type == 2 || pool_type == 3 || pool_type == 4) ? (chips2 < 2000) : (chips2 < 500);
        dpp::component row10; row10.set_type(dpp::cot_action_row);
        dpp::component ten;
        ten.set_type(dpp::cot_button)
           .set_label(ten_lbl)
           .set_id(pfx + "10_" + uid_s)
           .set_style(sty)
           .set_disabled(disabled);
        dpp::component back10;
        back10.set_type(dpp::cot_button).set_label("↩ 返回轉蛋機")
              .set_id("gacha_main_" + uid_s).set_style(dpp::cos_secondary);
        row10.add_component(ten); row10.add_component(back10);
        msg.add_component(row10);
    } else {
        dpp::component row; row.set_type(dpp::cot_action_row);
        dpp::component again, back_main;
        again.set_type(dpp::cot_button)
             .set_label(again_lbl)
             .set_id(bpfx + uid_s)
             .set_style(sty);
        back_main.set_type(dpp::cot_button).set_label("↩ 返回轉蛋機")
                 .set_id("gacha_main_" + uid_s).set_style(dpp::cos_secondary);
        row.add_component(again); row.add_component(back_main);
        msg.add_component(row);
    }
    return msg;
}

// ─── Equipment overview ───────────────────────────────────────────────────────

static dpp::message make_equip_msg(dpp::snowflake uid, const Pet& pet,
                                   const std::string& display_name,
                                   const std::string& avatar_url) {
    std::string uid_s = std::to_string((uint64_t)uid);
    PlayerEquipment eq;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        auto it = equipped_data.find(uid);
        if (it != equipped_data.end()) eq = it->second;
    }
    PetStats stats = calc_pet_stats(uid, pet);
    {
        int max_hp = stats.hp;
        std::lock_guard<std::mutex> lk(data_mutex);
        apply_pet_basic_set_bonus(uid, pet, stats.atk, stats.hp, max_hp, stats.def);
    }

    auto eq_line = [](const std::string& key) -> std::string {
        if (key.empty()) return "（空）";
        auto* gi = find_gacha_item(key);
        return gi ? (rarity_label(gi->rarity) + " " + gi->name) : key;
    };

    auto sc = calc_set_count(eq);
    int a = sc.count("A") ? sc["A"] : 0;
    int b = sc.count("B") ? sc["B"] : 0;
    int c = sc.count("C") ? sc["C"] : 0;
    int d = sc.count("D") ? sc["D"] : 0;
    int e = sc.count("E") ? sc["E"] : 0;
    int f = sc.count("F") ? sc["F"] : 0;
    auto tick = [](bool on) { return std::string(on ? "✅" : "⬜"); };

    std::string content = "## 🗡️ 裝備總覽\n";
    content += "⚔️ **武器** " + eq_line(eq.weapon) + "　";
    content += "🧤 **手套** " + eq_line(eq.glove) + "　";
    content += "👘 **套服** " + eq_line(eq.clothes) + "\n";
    content += "👟 **鞋子** " + eq_line(eq.shoes) + "　";
    content += "💎 **靈魂寶珠** " + eq_line(eq.orb) + "　";
    content += "💍 **戒指** " + eq_line(eq.ring) + "\n\n";
    content += "⚔️ **總攻擊力** " + std::to_string(stats.atk) + "　";
    content += "❤️ **總生命值** " + std::to_string(stats.hp) + "　";
    content += "🛡️ **總防禦力** " + std::to_string(stats.def);
    if (stats.crit_pct > 0) content += "　🗡️ **爆擊率** " + std::to_string(stats.crit_pct) + "%";
    if (stats.hermes_atk_pct != 100) content += "　⚡ **雙擊** " + std::to_string(stats.hermes_double_pct) + "%機率（攻擊力×" + std::to_string(stats.hermes_atk_pct) + "%）";
    content += "\n\n";
    content += "**✨ 套裝效果**\n";
    content += "**堅韌** (" + std::to_string(a) + "/4)  "
              + tick(a>=2) + " 2件：防禦力 +2　"
              + tick(a>=4) + " 4件：防禦力 +5\n";
    content += "**生命** (" + std::to_string(b) + "/4)  "
              + tick(b>=2) + " 2件：生命 +10　"
              + tick(b>=4) + " 4件：生命 +25\n";
    content += "**衝鋒** (" + std::to_string(c) + "/4)  "
              + tick(c>=2) + " 2件：攻擊力 +2　"
              + tick(c>=4) + " 4件：攻擊力 +5\n";
    content += "**江湖** (" + std::to_string(d) + "/4)  "
              + tick(d>=2) + " 2件：爆擊率 8%　"
              + tick(d>=4) + " 4件：爆擊率 20%\n";
    content += "**赫耳墨斯** (" + std::to_string(e) + "/4)  "
              + tick(e>=2) + " 2件：攻擊力-40%，50%機率攻擊兩下，爆擊傷害+10%　"
              + tick(e>=4) + " 4件：攻擊力-40%，必定攻擊兩下，爆擊傷害+25%\n";
    content += "**稻荷神** (" + std::to_string(f) + "/4)  "
              + tick(f>=2) + " 2件：50%機率在怪物狩獵（含王團、龍王）獲得額外戰利品　"
              + tick(f>=4) + " 4件：100%獲得額外戰利品\n";
    content += "\n-# 👤 " + display_name;

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE6, 0x7E, 0x22));
    container.add_component_v2(v2_section(content, avatar_url));

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    msg.add_component_v2(container);

    dpp::component row1; row1.set_type(dpp::cot_action_row);
    for (auto& [lbl, slot] : std::vector<std::pair<std::string,std::string>>{
            {"⚔️ 武器","W"},{"🧤 手套","G"},{"👘 套服","C"}}) {
        row1.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label(lbl).set_id("equip_slot_" + uid_s + "_" + slot).set_style(dpp::cos_primary));
    }
    msg.add_component_v2(row1);

    dpp::component row1b; row1b.set_type(dpp::cot_action_row);
    for (auto& [lbl, slot] : std::vector<std::pair<std::string,std::string>>{
            {"👟 鞋子","S"},{"💎 靈魂","K"},{"💍 戒指","R"}}) {
        row1b.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label(lbl).set_id("equip_slot_" + uid_s + "_" + slot).set_style(dpp::cos_primary));
    }
    msg.add_component_v2(row1b);

    dpp::component nav_row; nav_row.set_type(dpp::cot_action_row);
    nav_row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🏠 大廳").set_id("lobby_main_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(nav_row);
    return msg;
}

// ─── Equipment slot detail (inventory list for that slot) ────────────────────

static dpp::message make_equip_slot_msg(dpp::snowflake uid, const std::string& slot,
                                        const std::string& display_name,
                                        const std::string& avatar_url,
                                        int page = 0) {
    std::string uid_s = std::to_string((uint64_t)uid);
    PlayerEquipment eq;
    std::map<std::string, int> inv;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        auto eit = equipped_data.find(uid);
        if (eit != equipped_data.end()) eq = eit->second;
        auto iit = inventory_data.find(uid);
        if (iit != inventory_data.end()) inv = iit->second;
    }

    std::string cur_equipped;
    if      (slot == "W") cur_equipped = eq.weapon;
    else if (slot == "G") cur_equipped = eq.glove;
    else if (slot == "C") cur_equipped = eq.clothes;
    else if (slot == "S") cur_equipped = eq.shoes;
    else if (slot == "K") cur_equipped = eq.orb;
    else if (slot == "R") cur_equipped = eq.ring;

    // Collect items of this slot in inventory
    std::vector<const GachaItem*> items;
    for (auto& gi : GACHA_ITEMS) {
        if (gi.slot != slot) continue;
        auto it = inv.find(gi.key);
        if (it != inv.end() && it->second > 0) items.push_back(&gi);
    }

    // Sort by rarity desc
    auto rrank = [](const std::string& r) {
        if (r=="UR") return 3; if (r=="SR") return 2; if (r=="R") return 1; return 0;
    };
    std::sort(items.begin(), items.end(), [&](auto a, auto b) {
        return rrank(a->rarity) > rrank(b->rarity);
    });

    const int PER_PAGE = 4;
    int total_pages = std::max(1, ((int)items.size() + PER_PAGE - 1) / PER_PAGE);
    page = std::max(0, std::min(page, total_pages - 1));
    int start = page * PER_PAGE;
    int end   = std::min(start + PER_PAGE, (int)items.size());

    std::string cur_line = cur_equipped.empty() ? "（空）" : "";
    if (!cur_equipped.empty()) {
        auto* gi = find_gacha_item(cur_equipped);
        cur_line = gi ? (rarity_label(gi->rarity) + " **" + gi->name + "** " + stat_label(*gi)) : cur_equipped;
    }

    std::string content = "## " + slot_label(slot) + " 裝備選擇\n";
    content += "**目前裝備** " + cur_line + "\n\n";
    if (items.empty()) {
        content += "背包中沒有此部位的裝備。\n";
    } else {
        for (int i = start; i < end; i++) {
            auto* gi = items[i];
            int cnt = inv.count(gi->key) ? inv.at(gi->key) : 0;
            bool is_eq = (gi->key == cur_equipped);
            content += (is_eq ? "✅ " : "") + rarity_label(gi->rarity)
                  + " **" + gi->name + "** " + stat_label(*gi)
                  + " ×" + std::to_string(cnt) + "\n";
        }
        content += "\n-# 第 " + std::to_string(page+1) + "/" + std::to_string(total_pages) + " 頁  |  👤 " + display_name;
    }
    if (items.empty()) content += "\n-# 👤 " + display_name;

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE6, 0x7E, 0x22));
    container.add_component_v2(v2_section(content, avatar_url));

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    msg.add_component_v2(container);

    // Item buttons (current page)
    if (!items.empty()) {
        dpp::component item_row; item_row.set_type(dpp::cot_action_row);
        for (int i = start; i < end; i++) {
            auto* gi = items[i];
            bool is_eq = (gi->key == cur_equipped);
            item_row.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label((is_eq ? "✅ " : "") + gi->name)
                .set_id("equip_set_" + uid_s + "_" + gi->key)
                .set_style(is_eq ? dpp::cos_success : dpp::cos_secondary));
        }
        msg.add_component_v2(item_row);
    }

    // Pagination + back row
    dpp::component nav_row; nav_row.set_type(dpp::cot_action_row);
    if (page > 0) {
        nav_row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("◀ 上頁")
            .set_id("equip_slot_" + uid_s + "_" + slot + "_" + std::to_string(page-1))
            .set_style(dpp::cos_secondary));
    }
    if (page < total_pages - 1) {
        nav_row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("下頁 ▶")
            .set_id("equip_slot_" + uid_s + "_" + slot + "_" + std::to_string(page+1))
            .set_style(dpp::cos_secondary));
    }
    if (!cur_equipped.empty()) {
        nav_row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("脫下裝備").set_id("equip_unequip_" + uid_s + "_" + slot).set_style(dpp::cos_danger));
    }
    nav_row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回裝備總覽").set_id("equip_main_" + uid_s).set_style(dpp::cos_secondary));
    nav_row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🐾 寵物頁面").set_id("pet_refresh_" + uid_s).set_style(dpp::cos_secondary));
    if (!nav_row.components.empty()) msg.add_component_v2(nav_row);
    return msg;
}

// ─── Equipment compendium ─────────────────────────────────────────────────────

static dpp::message make_equipdex_main_msg(dpp::snowflake uid) {
    std::string uid_s = std::to_string((uint64_t)uid);
    dpp::embed e;
    e.set_title("⚔️  裝備圖鑑").set_color(0xE67E22);
    e.set_description("選擇套裝查看詳細資訊與圖片。");
    dpp::message msg; msg.add_embed(e);
    dpp::component row; row.set_type(dpp::cot_action_row);
    dpp::component menu;
    menu.set_type(dpp::cot_selectmenu).set_id("equipdex_set_" + uid_s)
        .set_placeholder("選擇套裝");
    menu.add_select_option(dpp::select_option("⚔️ 堅韌套裝","A","2件+2防禦 / 4件+5防禦"));
    menu.add_select_option(dpp::select_option("🌿 生命套裝","B","2件+10生命 / 4件+25生命"));
    menu.add_select_option(dpp::select_option("💥 衝鋒套裝","C","2件+2攻擊力 / 4件+5攻擊力"));
    menu.add_select_option(dpp::select_option("🗡️ 江湖套裝","D","2件8%爆擊率 / 4件20%爆擊率（爆擊雙倍傷害）"));
    menu.add_select_option(dpp::select_option("⚡ 赫耳墨斯套裝","E","2件-40%攻擊力+50%機率雙擊 / 4件-40%攻擊力+必定雙擊"));
    menu.add_select_option(dpp::select_option("🦊 稻荷神套裝","F","2件50%額外戰利品 / 4件100%額外戰利品"));
    menu.add_select_option(dpp::select_option("💎 靈魂寶珠","K","獨立UR單品"));
    menu.add_select_option(dpp::select_option("💍 戒指","R","獨立UR單品"));
    row.add_component(menu); msg.add_component(row);
    return msg;
}

static dpp::message make_equipdex_set_msg(dpp::snowflake uid, const std::string& set_tag) {
    std::string uid_s = std::to_string((uint64_t)uid);
    static const std::map<std::string,std::string> SET_NAMES = {
        {"A","堅韌"},{"B","生命"},{"C","衝鋒"},{"D","江湖"},{"E","赫耳墨斯"},{"F","稻荷神"},{"K","靈魂寶珠"},{"R","戒指"}
    };
    static const std::map<std::string,uint32_t> SET_COLORS = {
        {"A",0xE74C3C},{"B",0x2ECC71},{"C",0x3498DB},{"D",0x8E44AD},{"E",0xF1C40F},{"F",0xE67E22},{"K",0xFFD700},{"R",0x1ABC9C}
    };
    static const std::map<std::string,std::string> SET_BONUS = {
        {"A","2件效果：🛡️ 防禦力 +2\n4件效果：🛡️ 防禦力 +5"},
        {"B","2件效果：❤️ 生命 +10\n4件效果：❤️ 生命 +25（累積 +35）"},
        {"C","2件效果：⚔️ 攻擊力 +2\n4件效果：⚔️ 攻擊力 +5（累積 +7）"},
        {"D","2件效果：🗡️ 爆擊率 8%（爆擊造成雙倍傷害）\n4件效果：🗡️ 爆擊率 20%（不累積）"},
        {"F","2件效果：🦊 50%機率在怪物狩獵（含王團、龍王）獲得額外戰利品\n4件效果：🦊 100%獲得額外戰利品\n（額外戰利品＝把該場掉落表按機率比例抽一個，一定掉出來）"},
        {"E","2件效果：⚡ 攻擊力固定-40%，50%機率攻擊兩下，爆擊傷害+10%\n4件效果：⚡ 攻擊力固定-40%，必定攻擊兩下，爆擊傷害+25%（不累積）"},
        {"K","獨立 UR 單品，不計入套裝計數"},
        {"R","獨立 UR 單品，不計入套裝計數"}
    };
    std::string set_name = SET_NAMES.count(set_tag) ? SET_NAMES.at(set_tag) : set_tag;
    uint32_t color = SET_COLORS.count(set_tag) ? SET_COLORS.at(set_tag) : 0x95A5A6;

    // Collect items for this set（神名解放真名版不列入裝備圖鑑）
    std::vector<const GachaItem*> items;
    for (auto& gi : GACHA_ITEMS) {
        if (gi.key.size() > 5 && gi.key.compare(gi.key.size()-5, 5, "_TRUE") == 0) continue;
        if ((set_tag == "K" || set_tag == "R") ? gi.slot == set_tag : gi.set_tag == set_tag)
            items.push_back(&gi);
    }

    // Build description
    static const std::map<std::string,int> SLOT_ORDER = {{"W",0},{"G",1},{"C",2},{"S",3},{"K",4},{"R",5}};
    static const std::map<std::string,int> RARITY_ORDER = {{"C",0},{"R",1},{"SR",2},{"UR",3}};
    std::sort(items.begin(), items.end(), [](const GachaItem* a, const GachaItem* b) {
        int sa = SLOT_ORDER.count(a->slot) ? SLOT_ORDER.at(a->slot) : 9;
        int sb = SLOT_ORDER.count(b->slot) ? SLOT_ORDER.at(b->slot) : 9;
        if (sa != sb) return sa < sb;
        int ra = RARITY_ORDER.count(a->rarity) ? RARITY_ORDER.at(a->rarity) : 9;
        int rb = RARITY_ORDER.count(b->rarity) ? RARITY_ORDER.at(b->rarity) : 9;
        return ra < rb;
    });

    static const std::map<std::string,std::string> SLOT_LABEL = {
        {"W","⚔️武器"},{"G","🧤手套"},{"C","👘套服"},{"S","👟鞋子"},{"K","💎靈魂寶珠"},{"R","💍戒指"}
    };
    std::string desc;
    if (SET_BONUS.count(set_tag)) desc += "**套裝效果**\n" + SET_BONUS.at(set_tag) + "\n\n**裝備列表**\n";
    for (auto* gi : items) {
        std::string slot_s = SLOT_LABEL.count(gi->slot) ? SLOT_LABEL.at(gi->slot) : gi->slot;
        std::string stat_s = stat_label(*gi);
        desc += rarity_label(gi->rarity) + " `#" + std::to_string(gi->item_id) + "` **" + gi->name + "**"
              + "  " + slot_s + "  " + stat_s + "\n";
    }

    // Main embed
    dpp::embed e;
    e.set_title("⚔️  裝備圖鑑 — " + set_name + "套裝").set_color(color);
    e.set_description(desc);
    dpp::message msg; msg.add_embed(e);

    // Image embeds: one per item that has an image
    for (auto* gi : items) {
        if (gi->image_url.empty()) continue;
        dpp::embed ie;
        ie.set_color(rarity_color(gi->rarity));
        {
            dpp::embed_author auth;
            auth.name = rarity_label(gi->rarity) + " " + gi->name + "  #" + std::to_string(gi->item_id);
            ie.set_author(auth);
        }
        ie.set_image(gi->image_url);
        msg.add_embed(ie);
    }

    // Re-add dropdown so user can switch sets
    dpp::component row; row.set_type(dpp::cot_action_row);
    dpp::component menu;
    menu.set_type(dpp::cot_selectmenu).set_id("equipdex_set_" + uid_s)
        .set_placeholder("切換套裝");
    menu.add_select_option(dpp::select_option("⚔️ 堅韌套裝","A","2件+2防禦 / 4件+5防禦"));
    menu.add_select_option(dpp::select_option("🌿 生命套裝","B","2件+10生命 / 4件+25生命"));
    menu.add_select_option(dpp::select_option("💥 衝鋒套裝","C","2件+2攻擊力 / 4件+5攻擊力"));
    menu.add_select_option(dpp::select_option("🗡️ 江湖套裝","D","2件8%爆擊率 / 4件20%爆擊率（爆擊雙倍傷害）"));
    menu.add_select_option(dpp::select_option("⚡ 赫耳墨斯套裝","E","2件-40%攻擊力+50%機率雙擊 / 4件-40%攻擊力+必定雙擊"));
    menu.add_select_option(dpp::select_option("🦊 稻荷神套裝","F","2件50%額外戰利品 / 4件100%額外戰利品"));
    menu.add_select_option(dpp::select_option("💎 靈魂寶珠","K","獨立UR單品"));
    menu.add_select_option(dpp::select_option("💍 戒指","R","獨立UR單品"));
    row.add_component(menu); msg.add_component(row);
    return msg;
}

// ─── 寶珠合成 ─────────────────────────────────────────────────────────────────

struct OrbCraftInfo { std::string type, name, effect, shard; };
static const std::vector<OrbCraftInfo> ORB_CRAFT_LIST = {
    {"speed",      "迅捷狼王的寶珠", "單人必定先手；組隊：40%機率多行動一回合",              "orb_shard_speed"},
    {"athena",     "雅典娜的寶珠",   "單人：30%機率恢復8 HP；組隊：20%機率全體恢復5 HP",     "orb_shard_athena"},
    {"bear",       "巨山狂熊的寶珠", "單人：防禦降低怪物下兩次攻擊60%；組隊：防禦降低範圍攻擊傷害30%／集中攻擊傷害60%", "orb_shard_bear"},
    {"viking",     "維京的寶珠",     "HP≤50% 傷害×1.4，HP≤25% 傷害×1.7（被動狂暴）",        "orb_shard_viking"},
    {"wargod",     "狂怒戰神的寶珠", "攻擊力+10",                                            "orb_shard_wargod"},
    {"latus",      "拉圖斯的寶珠",   "HP≤50%時回復至80%（每場一次）",                        "orb_shard_latus"},
    {"darkdragon", "暗黑龍王的寶珠", "攻擊後回復造成傷害的 1/10（最多回10HP）",              "orb_shard_darkdragon"},
};

// ─── 神名解放：真名版寶珠 ───────────────────────────────────────────────────
struct AwakenInfo { std::string type, base_key, true_key, base_name, true_name, effect; };
static const std::vector<AwakenInfo> AWAKEN_LIST = {
    {"ur",          "EQ_K_UR",          "EQ_K_UR_TRUE",          "無名女神的寶珠", "秩序女神緹米斯的寶珠", "單人自身+8防禦；組隊全體+4防禦"},
    {"speed",       "EQ_K_SPEED",       "EQ_K_SPEED_TRUE",       "迅捷狼王的寶珠", "狼王加爾姆的寶珠",     "單人必定先手；組隊：55%機率多行動一回合"},
    {"wargod",      "EQ_K_WARGOD",      "EQ_K_WARGOD_TRUE",      "狂怒戰神的寶珠", "戰神瑪爾斯的寶珠",     "攻擊力+16"},
    {"lifegoddess", "EQ_K_LIFEGODDESS", "EQ_K_LIFEGODDESS_TRUE", "生命女神的寶珠", "生命女神蓋亞的寶珠",   "單人回復自身25%最大HP（每場4次）；組隊回復全體25%最大HP（每場1次）"},
    {"heroheart",   "EQ_K_HEROHEART",   "EQ_K_HEROHEART_TRUE",   "俠客之心",       "劍聖孤鴻的俠客之心",   "爆擊率+55%"},
    {"viking",      "EQ_K_VIKING",      "EQ_K_VIKING_TRUE",      "維京的寶珠",     "維京王拉格納的寶珠",   "HP≤50% 傷害×1.6，HP≤25% 傷害×2.0（被動狂暴）"},
    {"bear",        "EQ_K_BEAR",        "EQ_K_BEAR_TRUE",        "巨山狂熊的寶珠", "熊王貝奧武夫的寶珠",   "單人：防禦降低怪物下兩次攻擊75%；組隊：防禦降低範圍攻擊傷害30%／集中攻擊傷害65%"},
};
static const int AWAKEN_MATERIAL_NEED = 20;

static dpp::message make_craft_msg(dpp::snowflake uid) {
    std::map<std::string,int> inv;
    { std::lock_guard<std::mutex> lk(data_mutex); auto it = inventory_data.find(uid); if (it != inventory_data.end()) inv = it->second; }
    auto sc = [&](const std::string& k){ return inv.count(k) ? inv[k] : 0; };
    std::string uid_s = std::to_string((uint64_t)uid);

    int wig_cnt    = sc("col_bb_wig_broken");
    int undies_cnt = sc("col_bb_undies_broken");
    int yaya_cnt   = sc("col_yaya_torn_cloth");

    std::string content = "## 🔨 寶珠合成\n";
    content += "收集 **10 個碎片** 可合成對應的寶珠。\n";
    content += "碎片只有**怪物之王**會掉落（5%×2片 / 10%×1片）。\n";
    content += "🔶 **拉圖斯碎片** 從組隊遠征拉圖斯掉落（20%，1~4片）\n";
    content += "🌑 **暗黑龍王碎片** 從組隊遠征暗黑龍王掉落（20%，1~4片）\n\n";
    for (auto& o : ORB_CRAFT_LIST) {
        int cnt = sc(o.shard);
        content += "**" + o.name + "** 碎片：**" + std::to_string(cnt) + " / 10**　效果：" + o.effect + "\n";
    }
    content += "**Zoey散發氣味的秀髮** 戰損版：**" + std::to_string(wig_cnt) + " / 5**　效果：探索額外骰一次戰利品 10%（可疊加）\n";
    content += "**皮包遺失的粉紅內衣** 戰損版：**" + std::to_string(undies_cnt) + " / 5**　效果：探索完成返還資金 20%（可疊加）\n";
    content += "**呀呀撕裂的部分衣角** 戰損版：**" + std::to_string(yaya_cnt) + " / 5**　效果：組隊遠征攻擊時 0.5% 機率讓boss下回合無法行動（不可疊加）\n";

    int oracle_cnt = sc("oracle_fragment");
    std::string awaken_content = "## ✨ 神名解放\n";
    awaken_content += "用「原本的寶珠 ×1」＋「神諭殘片 ×" + std::to_string(AWAKEN_MATERIAL_NEED) + "」解放出真名版，效果強化，解放後不再是原本的樣子（真名版不會出現在裝備圖鑑）。\n";
    awaken_content += "🔮 **神諭殘片**：**" + std::to_string(oracle_cnt) + " / " + std::to_string(AWAKEN_MATERIAL_NEED) + "**（拉圖斯 40% 掉 1~5 片／暗黑龍王 65% 掉 3~7 片）\n\n";
    for (auto& a : AWAKEN_LIST) {
        int base_cnt = sc(a.base_key);
        awaken_content += "**" + a.base_name + "** → **" + a.true_name + "**　持有：**" + std::to_string(base_cnt) + "**　效果：" + a.effect + "\n";
    }

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x9B, 0x59, 0xB6));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(content));

    dpp::component awaken_container;
    awaken_container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xF1, 0xC4, 0x0F));
    awaken_container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(awaken_content));

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    msg.add_component_v2(container);

    for (int base = 0; base < (int)ORB_CRAFT_LIST.size(); base += 3) {
        dpp::component row; row.set_type(dpp::cot_action_row);
        for (int i = base; i < std::min(base + 3, (int)ORB_CRAFT_LIST.size()); i++) {
            int cnt = sc(ORB_CRAFT_LIST[i].shard);
            row.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("合成 " + ORB_CRAFT_LIST[i].name)
                .set_id("craft_orb_" + ORB_CRAFT_LIST[i].type + "_" + uid_s)
                .set_style(cnt >= 10 ? dpp::cos_primary : dpp::cos_secondary)
                .set_disabled(cnt < 10));
        }
        msg.add_component_v2(row);
    }

    msg.add_component_v2(awaken_container);
    for (int base = 0; base < (int)AWAKEN_LIST.size(); base += 3) {
        dpp::component row; row.set_type(dpp::cot_action_row);
        for (int i = base; i < std::min(base + 3, (int)AWAKEN_LIST.size()); i++) {
            int base_cnt = sc(AWAKEN_LIST[i].base_key);
            bool can = base_cnt >= 1 && oracle_cnt >= AWAKEN_MATERIAL_NEED;
            row.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("解放 " + AWAKEN_LIST[i].true_name)
                .set_id("craft_awaken_" + AWAKEN_LIST[i].type + "_" + uid_s)
                .set_style(can ? dpp::cos_success : dpp::cos_secondary)
                .set_disabled(!can));
        }
        msg.add_component_v2(row);
    }

    dpp::component bb_row; bb_row.set_type(dpp::cot_action_row);
    bb_row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("合成 Zoey散發氣味的秀髮").set_id("craft_bb_wig_" + uid_s)
        .set_style(wig_cnt >= 5 ? dpp::cos_primary : dpp::cos_secondary).set_disabled(wig_cnt < 5));
    bb_row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("合成 皮包遺失的粉紅內衣").set_id("craft_bb_undies_" + uid_s)
        .set_style(undies_cnt >= 5 ? dpp::cos_primary : dpp::cos_secondary).set_disabled(undies_cnt < 5));
    bb_row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("合成 呀呀的星輝霓裳").set_id("craft_yaya_" + uid_s)
        .set_style(yaya_cnt >= 5 ? dpp::cos_primary : dpp::cos_secondary).set_disabled(yaya_cnt < 5));
    msg.add_component_v2(bb_row);

    dpp::component nav; nav.set_type(dpp::cot_action_row);
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🏠 大廳").set_id("lobby_main_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(nav);
    return msg;
}

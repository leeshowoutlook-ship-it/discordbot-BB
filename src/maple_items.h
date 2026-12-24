#pragma once
#include <string>
#include <vector>
#include <algorithm>
#include <cstdint>

// ─── 楓之谷世界：裝備／卷軸定義 ─────────────────────────────────────────────
// 這個檔案只放「純資料」：裝備（武器/防具/耳環）與卷軸的定義表。
// 找裝備/卷軸、套用效果等邏輯留在 maple.h，這裡只負責越長越多的資料本體。

struct MapleItemDef {
    std::string key, name, slot;
    int  level_req     = 0; // 限制等級
    int  primary_req   = 0; // 限制主屬性（依角色目前職業的主屬性判斷）
    int  secondary_req = 0; // 限制副屬性
    bool sellable       = true;
    int  atk_bonus      = 0;
    int  atk_speed_sec  = 60; // 武器攻速（秒／下）：30最快 45較快 60普通 75較慢 90最慢
    int  str_bonus = 0, dex_bonus = 0, int_bonus = 0, luk_bonus = 0; // 裝備提供的能力值
    std::string weapon_type; // 武器類型（法杖/拳套/匕首/弓/弩/大劍/棒子），非武器留空
    std::string job_req;     // 職業限制（一轉職業key，"" = 無限制）
    int64_t price = 0;       // 裝備商店售價（瘋幣），0 = 非商店販售
    int  item_id = 0;        // 交易用數字ID
    int  primary_generic   = 0; // 給予「穿戴者當前職業主屬性」+N（防具用，不分職業）
    int  secondary_generic = 0; // 給予「穿戴者當前職業副屬性」+N
    std::vector<std::string> offhand_wtypes; // 副武器限定：主武器類型需符合其中之一（空＝不限；只有 slot=="offhand" 用得到）
    bool shop = true; // 是否上架裝備商店（false＝不上架，但仍可裝備/交易/賣給系統，price 照樣算售價）
    int  str_req = 0, dex_req = 0, int_req = 0, luk_req = 0; // 指定能力值需求（跟主/副屬性需求分開，例如奇型刀要力量100）
    std::string offhand_main_key; // 副武器限定：主武器必須是這一把（item key），空＝不限
    double primary_coef_bonus = 0; // 穿著時主屬性係數（武器係數）額外 +N
    std::string desc;             // 道具說明（雜物類用，背包會顯示）
};

// 武器：8 種類型 × 7 個等級階（等級 10/30/50/70/100/120/150）
struct MapleWeaponTypeDef {
    std::string type_cn;        // 中文武器類型（給技能武器需求比對）
    std::string type_key;       // 內部 key 片段
    std::string job_req;        // 一轉職業 key
    std::string primary_stat;   // 給予的主屬性種類（str/dex/int/luk）
    int         speed_sec;
    int         atk[7];
};
static const std::vector<MapleWeaponTypeDef> MAPLE_WEAPON_TYPES = {
    {"大劍", "gsword",  "warrior", "str", 75, {22,40,55,70,92,108,120}},
    {"法杖", "staff",   "mage",    "int", 90, {40,70,85,102,135,170,210}},
    {"拳套", "claw",    "thief",   "luk", 45, {12,24,35,46,57,64,74}},
    {"匕首", "dagger",  "thief",   "luk", 45, {25,40,54,68,90,108,118}},
    {"弩",   "xbow",    "archer",  "dex", 60, {19,35,52,67,88,103,115}},
    {"弓",   "bow",     "archer",  "dex", 60, {13,29,43,56,75,88,99}},
};
static const int   MAPLE_WPN_TIER_LV[7]    = {10, 30, 50, 70, 100, 120, 150};
static const int64_t MAPLE_WPN_TIER_PRICE[7] = {3000, 5000, 10000, 25000, 60000, 200000, 1000000};
static const char* MAPLE_WPN_TIER_NAME[7]  = {"鐵製", "精鋼", "秘銀", "山銅", "黯金", "龍鱗", "傳說"};

// ─── 防具：頭盔／套服／手套／鞋子，各 7 階（等級 10/30/50/70/100/120/150）────
// 副屬性限制 = 等級 − 10。售價／屬性由武器階價衍生（見下方註解）。
static const int MAPLE_ARMOR_TIER_LV[7] = {10, 30, 50, 70, 100, 120, 150};

struct MapleArmorDef {
    std::string slot;     // helmet / clothes / glove / shoes / ring / necklace
    std::string slot_cn;  // 頭盔 / 套服 / 手套 / 鞋子 / 戒指 / 項鍊
    int64_t price[7];     // 售價（瘋幣）
    int     primary[7];   // 給予「穿戴者主屬性」+N
    int     secondary[7]; // 給予「穿戴者副屬性」+N
    int     id_base;      // 這個部位7階裝備的起始 item_id（id_base ~ id_base+6），固定寫死避免加新部位時跟其他道具ID撞號
};
static const std::vector<MapleArmorDef> MAPLE_ARMORS = {
    //  價格：套服 = 武器階價×0.75 進位到最高位；戒指=×0.5、項鍊=×0.6；頭/手/鞋 = 武器階價×0.4 進位到最高位
    //  頭盔  主 = 等級/10−1   副 = 等級/10+1
    //  套服  主 = 等級/10+2   副 = 等級/10
    //  手套  主 = (等級−10)/20 副 = (等級−30)/20（皆不低於 0，整數除法）
    //  鞋子  主 = 0            副 = 等級/5
    //  戒指  主 = 等級/10      副 = 等級/10
    //  項鍊  主 = 等級/10+3    副 = 等級/10+2
    //  slot        cn     price ── 等級      10    30    50     70     100     120      150
    { "helmet",   "頭盔", { 2000, 2000, 4000, 10000, 30000,  80000, 400000 }, { 0,  2,  4,  6,  9, 11, 14 }, { 2,  4,  6,  8, 11, 13, 16 }, 96661 },
    { "clothes",  "套服", { 3000, 4000, 8000, 20000, 50000, 200000, 800000 }, { 3,  5,  7,  9, 12, 14, 17 }, { 1,  3,  5,  7, 10, 12, 15 }, 96668 },
    { "glove",    "手套", { 2000, 2000, 4000, 10000, 30000,  80000, 400000 }, { 0,  1,  2,  3,  4,  5,  7 }, { 0,  0,  1,  2,  3,  4,  6 }, 96675 },
    { "shoes",    "鞋子", { 2000, 2000, 4000, 10000, 30000,  80000, 400000 }, { 0,  0,  0,  0,  0,  0,  0 }, { 2,  6, 10, 14, 20, 24, 30 }, 96682 },
    { "ring",     "戒指", { 2000, 3000, 5000, 20000, 30000, 100000, 500000 }, { 1,  3,  5,  7, 10, 12, 15 }, { 1,  3,  5,  7, 10, 12, 15 }, 96710 },
    { "necklace", "項鍊", { 2000, 3000, 6000, 20000, 40000, 200000, 600000 }, { 4,  6,  8, 10, 13, 15, 18 }, { 3,  5,  7,  9, 12, 14, 17 }, 96717 },
};

// ─── 副武器：飛鏢／雙刀／魔導書／聖典／瞄準鏡／盾牌，各7階（等級同武器：10/30/50/70/100/120/150）──
// 能不能裝備依主武器類型（魔導書/聖典再加職業）限定，判斷邏輯在 maple.h 的 maple_meets_requirement()。
// 副屬性加成沿用跟「手套」同一套數字；攻擊力／主屬性則逐階各自設計（每階都不超過對應主武器同階數字），
// 目標是讓 70 等、技能點滿、所有裝備都套用同一套 60% 卷軸的情況下，六種副武器對應的職業 DPM 打平。
// 目前只有 30 等（index 1）做過這輪 DPM 計算，其餘階數的攻擊力暫時是 0、主屬性沿用舊的手套數字，之後再逐階補上。
struct MapleOffhandDef {
    std::string key_prefix, name;
    std::vector<std::string> wtypes; // 主武器類型需符合其中之一
    std::string job_req;             // 額外的職業限制（""=無）
    int id_base;
    int atk[7];     // 每階攻擊力加成
    int primary[7]; // 每階主屬性加成
    std::string name30; // 30等專屬命名（目前只有這階手工設計過名字，其餘階數還是用「階名＋種類」的預設命名）
};
static const std::vector<MapleOffhandDef> MAPLE_OFFHANDS = {
    // key           name      wtypes        job_req         id_base  atk(10/30/50/70/100/120/150)   primary(同上)         name30
    // 10等「新手訓練用」版本：數值＝30等版本/5（藍色蘑菇王掉落），不是常規商店分階
    { "oh_dart",      "飛鏢",   {"拳套"},     "",           96730, {2, 10, 0,0,0,0,0}, {4, 20, 2,3,4,5,7}, "疾風飛鏢" },
    { "oh_dualblade", "雙刀",   {"匕首"},     "",           96740, {3, 15, 0,0,0,0,0}, {4, 20, 2,3,4,5,7}, "夜梟雙刀" },
    { "oh_grimoire",  "魔導書", {"法杖"},     "icelightning", 96750, {7, 35, 0,0,0,0,0}, {4, 20, 2,3,4,5,7}, "寒冰魔導書" },
    { "oh_bible",     "聖典",   {"法杖"},     "priest",     96760, {8, 38, 0,0,0,0,0}, {4, 20, 2,3,4,5,7}, "聖光典籍" },
    { "oh_scope",     "瞄準鏡", {"弓","弩"},  "",           96770, {1,  5, 0,0,0,0,0}, {4, 20, 2,3,4,5,7}, "鷹眼瞄準鏡" },
    { "oh_shield",    "盾牌",   {"大劍"},     "",           96780, {4, 20, 0,0,0,0,0}, {4, 20, 2,3,4,5,7}, "精鋼壁盾" },
};
static const int     MAPLE_OFFHAND_SECONDARY[7] = { 0,  0,  1,  2,  3,  4,  6 }; // 跟手套同一套，副屬性還沒逐階重新設計

static const std::vector<MapleItemDef>& maple_items() {
    static const std::vector<MapleItemDef> v = []{
        std::vector<MapleItemDef> items;
        items.push_back({"wooden_sword", "新手木劍", "weapon", 0, 0, 0, false, 10, 60, 0, 0, 0, 0, "大劍", "", 0, 96600});
        int idx = 0;
        for (auto& wt : MAPLE_WEAPON_TYPES) {
            for (int t = 0; t < 7; t++) {
                MapleItemDef it;
                it.key   = "wpn_" + wt.type_key + "_" + std::to_string(MAPLE_WPN_TIER_LV[t]);
                it.name  = std::string(MAPLE_WPN_TIER_NAME[t]) + wt.type_cn;
                it.slot  = "weapon";
                it.level_req = MAPLE_WPN_TIER_LV[t];
                it.primary_req   = 0;
                it.secondary_req = MAPLE_WPN_TIER_LV[t];      // 副屬性限制 = 等級
                it.sellable      = true;
                it.atk_bonus     = wt.atk[t];
                it.atk_speed_sec = wt.speed_sec;
                int pb = MAPLE_WPN_TIER_LV[t] / 10;           // 主屬性加成 = 等級/10
                if      (wt.primary_stat == "str") it.str_bonus = pb;
                else if (wt.primary_stat == "dex") it.dex_bonus = pb;
                else if (wt.primary_stat == "int") it.int_bonus = pb;
                else                               it.luk_bonus = pb;
                it.weapon_type = wt.type_cn;
                it.job_req     = wt.job_req;
                it.price       = MAPLE_WPN_TIER_PRICE[t];
                it.item_id     = 96601 + idx * 7 + t;         // 96601..96656
                items.push_back(it);
            }
            idx++;
        }
        // 初階耳環：所有人可買，無等級／屬性／職業限制、無加成
        {
            MapleItemDef e;
            e.key = "earring_basic";
            e.name = "初階耳環";
            e.slot = "earring";
            e.sellable = true;
            e.atk_speed_sec = 60;
            e.price = 3000;
            e.item_id = 96660;
            items.push_back(e);
        }
        // 防具：頭盔／套服／手套／鞋子／戒指／項鍊 × 7 階（item_id 各自對應 ar.id_base ~ +6）
        for (auto& ar : MAPLE_ARMORS) {
            for (int t = 0; t < 7; t++) {
                MapleItemDef it;
                it.key   = "arm_" + ar.slot + "_" + std::to_string(MAPLE_ARMOR_TIER_LV[t]);
                it.name  = std::string(MAPLE_WPN_TIER_NAME[t]) + ar.slot_cn;
                it.slot  = ar.slot;
                it.level_req     = MAPLE_ARMOR_TIER_LV[t];
                it.secondary_req = std::max(0, MAPLE_ARMOR_TIER_LV[t] - 10); // 副屬性限制 = 等級−10
                it.sellable  = true;
                it.price     = ar.price[t];
                it.primary_generic   = ar.primary[t];
                it.secondary_generic = ar.secondary[t];
                it.item_id   = ar.id_base + t;
                // 50等以上的戒指／項鍊不上架商店（只能靠掉落/交易取得，仍可裝備、賣給系統）
                if ((ar.slot == "ring" || ar.slot == "necklace") && MAPLE_ARMOR_TIER_LV[t] >= 50)
                    it.shop = false;
                items.push_back(it);
            }
        }
        // 副武器：飛鏢／雙刀／魔導書／聖典／瞄準鏡／盾牌。正式版只有 30 等；
        // 另外有一個 10 等「新手訓練用」版本（藍色蘑菇王掉落，數值＝30等/5），不是常規商店分階。
        for (auto& oh : MAPLE_OFFHANDS) {
            for (int t : {0, 1}) { // 0=10等「新手訓練用」、1=30等正式版
                MapleItemDef it;
                it.key   = oh.key_prefix + "_" + std::to_string(MAPLE_ARMOR_TIER_LV[t]);
                it.name  = (t == 0) ? ("新手訓練用" + oh.name)
                                    : (!oh.name30.empty() ? oh.name30 : (std::string(MAPLE_WPN_TIER_NAME[t]) + oh.name));
                it.slot  = "offhand";
                it.level_req     = MAPLE_ARMOR_TIER_LV[t];
                it.secondary_req = std::max(0, MAPLE_ARMOR_TIER_LV[t] - 10);
                it.sellable  = true;  // 仍可用 !交易 跟其他玩家交換，只是不上架商店、也不能賣給遊戲換瘋幣
                it.price     = 0;     // 不上架裝備商店
                it.atk_bonus = oh.atk[t];
                it.primary_generic   = oh.primary[t];
                it.secondary_generic = MAPLE_OFFHAND_SECONDARY[t];
                it.job_req   = oh.job_req;
                it.offhand_wtypes = oh.wtypes;
                it.item_id   = oh.id_base + t;
                items.push_back(it);
            }
        }
        // 蝮蛇專用副武器：毒藥瓶。轉職成蝮蛇時自動獲得，等級限制120，限制匕首主武器，
        // 攻擊力+10，另外毒屬性傷害×1.05（跟毒雨等其他毒屬性倍率加算，不乘算，判定寫在 maple.h 的傷害計算裡）。
        // 轉職成蝮蛇後舊神偷線的雙刀不能再裝備，是否能裝這把則由 maple_meets_requirement() 的特判決定（職業限制欄位表達不了「同一職業的某個媒介分支」）
        {
            MapleItemDef e;
            e.key = "oh_poison_vial_120";
            e.name = "毒藥瓶";
            e.slot = "offhand";
            e.level_req = 120;
            e.sellable = true;
            e.shop = false; // 不上架商店，只能靠轉職蝮蛇取得（或交易）
            e.price = 0;
            e.atk_bonus = 10;
            e.offhand_wtypes = {"匕首"};
            e.item_id = 96858;
            items.push_back(e);
        }
        // 特殊裝備：蝸牛殼耳環，無職業／等級／屬性要求，全屬性+3（不在商店販售，price=0）
        {
            MapleItemDef e;
            e.key = "earring_snail";
            e.name = "蝸牛殼耳環";
            e.slot = "earring";
            e.sellable = true;
            e.atk_speed_sec = 60;
            e.str_bonus = 3; e.dex_bonus = 3; e.int_bonus = 3; e.luk_bonus = 3;
            e.price = 0;
            e.item_id = 96689;
            items.push_back(e);
        }
        // 特殊武器：原始人棒槌（棒子），無職業限制，等級限制10，無副屬性限制，
        // 攻擊力50、主屬性+50、副屬性+30（用 primary_generic/secondary_generic 依穿戴者當下職業判斷，不分職業都吃得到）
        // 樹妖王 1% 掉落，不在商店販售
        {
            MapleItemDef e;
            e.key = "wpn_rod_club";
            e.name = "原始人棒槌";
            e.slot = "weapon";
            e.level_req = 10;
            e.sellable = true;
            e.atk_bonus = 50;
            e.atk_speed_sec = 60;
            e.weapon_type = "棒子";
            e.primary_generic = 50;
            e.secondary_generic = 30;
            e.price = 0;
            e.item_id = 96690;
            items.push_back(e);
        }
        // 冥界武器系列：8種一般武器類型都各一把（不含棒子），等級限制20、副屬性限制20，
        // 攻擊力＝10等裝與30等裝的平均、再依武器各自加一點；主屬性+5（吃該武器類型原本對應的那個屬性）。
        // 冥界幽靈（地鐵三號站）掉落，不在商店販售。
        {
            struct UwWpn { std::string type_cn, type_key, job_req, stat; int speed; int atk; int item_id; };
            static const std::vector<UwWpn> UW_WPNS = {
                {"大劍", "gsword",  "warrior", "str", 75, 34, 96691},
                {"法杖", "staff",   "mage",    "int", 90, 58, 96692},
                {"拳套", "claw",    "thief",   "luk", 45, 21, 96693},
                {"匕首", "dagger",  "thief",   "luk", 45, 36, 96694},
                {"弩",   "xbow",    "archer",  "dex", 60, 30, 96695},
                {"弓",   "bow",     "archer",  "dex", 60, 27, 96696},
            };
            for (auto& w : UW_WPNS) {
                MapleItemDef e;
                e.key = "wpn_underworld_" + w.type_key;
                e.name = "冥界" + w.type_cn;
                e.slot = "weapon";
                e.level_req = 20;
                e.secondary_req = 20;
                e.sellable = true;
                e.atk_bonus = w.atk;
                e.atk_speed_sec = w.speed;
                e.weapon_type = w.type_cn;
                e.job_req = w.job_req;
                if      (w.stat == "str") e.str_bonus = 5;
                else if (w.stat == "dex") e.dex_bonus = 5;
                else if (w.stat == "int") e.int_bonus = 5;
                else                      e.luk_bonus = 5;
                e.price = 0;
                e.item_id = w.item_id;
                items.push_back(e);
            }
        }
        // 冥界套服：等級限制20、無屬性限制，主屬性+0、副屬性+10。冥界幽靈掉落，不在商店販售。
        {
            MapleItemDef e;
            e.key = "arm_underworld_clothes";
            e.name = "冥界套服";
            e.slot = "clothes";
            e.level_req = 20;
            e.sellable = true;
            e.atk_speed_sec = 60;
            e.secondary_generic = 10;
            e.price = 0;
            e.item_id = 96699;
            items.push_back(e);
        }
        // 黃金杖：法杖，限制等級40、限制副屬性20，攻擊力80、主屬性(智力)+5。殭屍猴王5%掉落，不在商店販售。
        {
            MapleItemDef e;
            e.key = "wpn_golden_staff";
            e.name = "黃金杖";
            e.slot = "weapon";
            e.level_req = 40;
            e.secondary_req = 20;
            e.sellable = true;
            e.atk_bonus = 80;
            e.atk_speed_sec = 90;
            e.weapon_type = "法杖";
            e.job_req = "mage";
            e.int_bonus = 5;
            e.price = 0;
            e.item_id = 96701;
            items.push_back(e);
        }
        // 狼牙：拳套，限制等級40、限制副屬性30，攻擊力30、主屬性(幸運)+7。裝備這把武器時「雙飛閃」攻速額外快一階（見 maple_atk_speed_sec）。
        // 雪山巨狼5%掉落，不在商店販售。
        {
            MapleItemDef e;
            e.key = "wpn_wolf_fang";
            e.name = "狼牙";
            e.slot = "weapon";
            e.level_req = 40;
            e.secondary_req = 30;
            e.sellable = true;
            e.atk_bonus = 30;
            e.atk_speed_sec = 45;
            e.weapon_type = "拳套";
            e.job_req = "thief";
            e.luk_bonus = 7;
            e.price = 0;
            e.item_id = 96724;
            items.push_back(e);
        }
        // 螃蟹鉗：手套，無職業限制、無副屬性限制，攻擊力+1。寄居蟹 0.5% 掉落，不在商店販售。
        {
            MapleItemDef e;
            e.key = "arm_crab_claw";
            e.name = "螃蟹鉗";
            e.slot = "glove";
            e.sellable = true;
            e.atk_bonus = 3;
            e.atk_speed_sec = 60;
            e.price = 0;
            e.item_id = 96725;
            items.push_back(e);
        }
        // 狼牙項鏈：項鍊，無職業限制、限制等級30、無副屬性限制，全屬性(力/敏/智/幸)各+12。
        // 冰雪狼王掉落，不在商店販售。
        {
            MapleItemDef e;
            e.key = "necklace_wolf_fang";
            e.name = "狼牙項鏈";
            e.slot = "necklace";
            e.level_req = 30;
            e.sellable = true;
            e.atk_speed_sec = 60;
            e.str_bonus = 12; e.dex_bonus = 12; e.int_bonus = 12; e.luk_bonus = 12;
            e.price = 0;
            e.item_id = 96726;
            items.push_back(e);
        }
        // 狼王象徵：材料道具，放背包「其他」分頁，目前無作用。冰雪狼王掉落，不在商店販售。
        {
            MapleItemDef e;
            e.key = "mat_wolf_king_token";
            e.name = "狼王象徵";
            e.slot = "material";
            e.sellable = true;
            e.atk_speed_sec = 60;
            e.price = 0;
            e.item_id = 96727;
            items.push_back(e);
        }
        // 女皇的象徵：材料道具，放背包「其他」分頁，目前無作用。西格諾斯掉落，不在商店販售。
        {
            MapleItemDef e;
            e.key = "mat_empress_token";
            e.name = "女皇的象徵";
            e.slot = "material";
            e.sellable = true;
            e.atk_speed_sec = 60;
            e.price = 0;
            e.item_id = 96792;
            items.push_back(e);
        }
        // 西格諾斯的誓約戒指：戒指，限制等級40、無副屬性限制、無職業限制，全屬性(力/敏/智/幸)各+10。
        // 西格諾斯掉落，不在商店販售。
        {
            MapleItemDef e;
            e.key = "ring_cygnus_oath";
            e.name = "西格諾斯的誓約戒指";
            e.slot = "ring";
            e.level_req = 40;
            e.sellable = true;
            e.atk_speed_sec = 60;
            e.str_bonus = 10; e.dex_bonus = 10; e.int_bonus = 10; e.luk_bonus = 10;
            e.price = 0;
            e.item_id = 96793;
            items.push_back(e);
        }
        // 掌刺：匕首，限制等級40、限制副屬性70，攻擊力59、主屬性(幸運)+10。仙人長老1%掉落，不在商店販售。
        {
            MapleItemDef e;
            e.key = "wpn_palm_spike";
            e.name = "掌刺";
            e.slot = "weapon";
            e.level_req = 40;
            e.secondary_req = 70;
            e.sellable = true;
            e.atk_bonus = 59;
            e.atk_speed_sec = 45;
            e.weapon_type = "匕首";
            e.job_req = "thief";
            e.luk_bonus = 10;
            e.price = 0;
            e.item_id = 96790;
            items.push_back(e);
        }
        // 打狗棒：大劍，限制等級40、無副屬性限制，攻速普通(60秒)，攻擊力42。仙人娃娃1%掉落，不在商店販售。
        {
            MapleItemDef e;
            e.key = "wpn_dog_beat_stick";
            e.name = "打狗棒";
            e.slot = "weapon";
            e.level_req = 40;
            e.sellable = true;
            e.atk_bonus = 42;
            e.atk_speed_sec = 60;
            e.weapon_type = "大劍";
            e.job_req = "warrior";
            e.price = 0;
            e.item_id = 96791;
            items.push_back(e);
        }
        // 芽孢武器系列（藍色蘑菇王掉落）：限制等級80、限制副屬性100，攻擊力抓80等該武器類型的內插值，
        // 強化上限特別開到10次（見 maple_enh_max_slots），不在商店販售。
        {
            MapleItemDef e;
            e.key = "wpn_spore_sword"; e.name = "孢形劍"; e.slot = "weapon";
            e.level_req = 80; e.secondary_req = 100; e.sellable = true;
            e.atk_bonus = 77; e.atk_speed_sec = 75; e.weapon_type = "大劍";
            e.price = 0; e.item_id = 96794;
            items.push_back(e);
        }
        {
            MapleItemDef e;
            e.key = "wpn_spore_sniper"; e.name = "芽孢狙擊槍"; e.slot = "weapon";
            e.level_req = 80; e.secondary_req = 100; e.sellable = true;
            e.atk_bonus = 64; e.atk_speed_sec = 45; e.weapon_type = "弩"; // 比一般弩快一階攻速（60→45）
            e.price = 0; e.item_id = 96795;
            items.push_back(e);
        }
        {
            MapleItemDef e;
            e.key = "wpn_spore_rifle"; e.name = "芽孢步槍"; e.slot = "weapon";
            e.level_req = 80; e.secondary_req = 100; e.sellable = true;
            e.atk_bonus = 62; e.atk_speed_sec = 60; e.weapon_type = "弓";
            e.price = 0; e.item_id = 96796;
            items.push_back(e);
        }
        {
            MapleItemDef e;
            e.key = "wpn_spore_staff"; e.name = "孢子杖"; e.slot = "weapon";
            e.level_req = 80; e.secondary_req = 100; e.sellable = true;
            e.atk_bonus = 113; e.atk_speed_sec = 90; e.weapon_type = "法杖";
            e.price = 0; e.item_id = 96797;
            items.push_back(e);
        }
        // 芽孢鞋（藍色蘑菇王掉落）：限制等級60、無副屬性限制、無加成，但強化上限特別開到10次（見 maple_enh_max_slots）。
        {
            MapleItemDef e;
            e.key = "arm_spore_shoes"; e.name = "芽孢鞋"; e.slot = "shoes";
            e.level_req = 60; e.sellable = true;
            e.atk_speed_sec = 60;
            e.price = 0; e.item_id = 96798;
            items.push_back(e);
        }
        // 潛能方塊：材料道具，洗裝備潛能消耗用。目前無掉落/購買來源，不在商店販售。
        {
            MapleItemDef e;
            e.key = "potential_cube";
            e.name = "潛能方塊";
            e.slot = "material";
            e.desc = "洗裝備潛能用（!楓之谷 → 洗潛能）。每洗一次有機率提升品質：普通→稀有 8%、稀有→史詩 4%、史詩→傳說 2%";
            e.sellable = true;
            e.atk_speed_sec = 60;
            e.price = 0;
            e.item_id = 96799;
            items.push_back(e);
        }
        // 高級潛能方塊：材料道具，洗潛能時品質直接升到史詩（史詩→傳說 5%）再洗一次。殘暴炎魔掉落，不在商店販售。
        {
            MapleItemDef e;
            e.key = "potential_cube_adv";
            e.name = "高級潛能方塊";
            e.slot = "material";
            e.desc = "洗裝備潛能用。品質低於史詩時直接升到「史詩」再洗；史詩→傳說 5%（一般方塊 2%）";
            e.sellable = true;
            e.atk_speed_sec = 60;
            e.price = 0;
            e.item_id = 96872;
            items.push_back(e);
        }
        // 炎魔象徵：材料道具，放背包「其他」分頁，可在特殊商店換潛能方塊。殘暴炎魔掉落，不在商店販售。
        {
            MapleItemDef e;
            e.key = "mat_flame_demon_token";
            e.name = "炎魔象徵";
            e.slot = "material";
            e.sellable = true;
            e.atk_speed_sec = 60;
            e.price = 0;
            e.item_id = 96800;
            items.push_back(e);
        }
        // 炎魔硬幣：材料道具，放背包「其他」分頁。殘暴炎魔掉落（80%，一次1~4個），用途之後再設計，可交易。
        {
            MapleItemDef e;
            e.key = "mat_flame_demon_coin";
            e.name = "炎魔硬幣";
            e.slot = "material";
            e.desc = "殘暴炎魔身上掉落的硬幣";
            e.sellable = true;
            e.atk_speed_sec = 60;
            e.price = 0;
            e.item_id = 96874;
            items.push_back(e);
        }
        // 米伽勒的平底鍋：法杖，限制等級90、限制副屬性100、限職業法師，攻速比一般法杖快兩階(90→60)，
        // 攻擊力55、主屬性(智力)+15。黑輪王（夜市徒步區7/7-1）掉落，不在商店販售。
        {
            MapleItemDef e;
            e.key = "wpn_michael_pan";
            e.name = "米伽勒的平底鍋";
            e.slot = "weapon";
            e.level_req = 90;
            e.secondary_req = 100;
            e.sellable = true;
            e.atk_bonus = 55;
            e.atk_speed_sec = 60;
            e.weapon_type = "法杖";
            e.job_req = "mage";
            e.int_bonus = 15;
            e.price = 0;
            e.item_id = 96801;
            items.push_back(e);
        }
        // 冰藍色滑雪板：棒子，無職業限制、無等級限制，攻速最快(30)，攻擊力90，無屬性加成。
        // 雪人之谷（雪毛怪人）0.5% 掉落，不在商店販售。
        {
            MapleItemDef e;
            e.key = "wpn_ice_blue_skis";
            e.name = "冰藍色滑雪板";
            e.slot = "weapon";
            e.sellable = true;
            e.atk_bonus = 90;
            e.atk_speed_sec = 30;
            e.weapon_type = "棒子";
            e.price = 0;
            e.item_id = 96804;
            items.push_back(e);
        }
        // 紅色武士刀：大劍，限職業劍士、限制等級110、限制副屬性150，攻速比一般大劍(75)快一階段(60)，攻擊力68。
        // 多多（回憶之路5）3% 掉落，不在商店販售。
        {
            MapleItemDef e;
            e.key = "wpn_red_katana";
            e.name = "紅色武士刀";
            e.slot = "weapon";
            e.level_req = 110;
            e.secondary_req = 150;
            e.sellable = true;
            e.atk_bonus = 68;
            e.atk_speed_sec = 60;
            e.weapon_type = "大劍";
            e.job_req = "warrior";
            e.price = 0;
            e.item_id = 96805;
            items.push_back(e);
        }
        // 冷凍金槍魚狙擊槍：弩，限職業弓手、限制等級110、限制副屬性100，攻速比一般弩(60)慢一階段(75)，攻擊力115。
        // 多多（回憶之路5）3% 掉落，不在商店販售。
        {
            MapleItemDef e;
            e.key = "wpn_frozen_tuna_sniper";
            e.name = "冷凍金槍魚狙擊槍";
            e.slot = "weapon";
            e.level_req = 110;
            e.secondary_req = 100;
            e.sellable = true;
            e.atk_bonus = 115;
            e.atk_speed_sec = 75;
            e.weapon_type = "弩";
            e.job_req = "archer";
            e.price = 0;
            e.item_id = 96806;
            items.push_back(e);
        }
        // 暗紅色磚頭型精準射手步槍：弓，限職業弓手、限制等級110、限制副屬性100，攻速比一般弓(60)慢兩階段(90)，攻擊力150。
        // 多多（回憶之路5）3% 掉落，不在商店販售。
        {
            MapleItemDef e;
            e.key = "wpn_dark_red_brick_rifle";
            e.name = "暗紅色磚頭型精準射手步槍";
            e.slot = "weapon";
            e.level_req = 110;
            e.secondary_req = 100;
            e.sellable = true;
            e.atk_bonus = 150;
            e.atk_speed_sec = 90;
            e.weapon_type = "弓";
            e.job_req = "archer";
            e.price = 0;
            e.item_id = 96807;
            items.push_back(e);
        }
        // ── 咕咕鐘（野外首領，60等）掉落：每樣 2%，都不在商店販售 ──────────────────
        auto wpn = [&](const char* key, const char* name, const char* wtype, const char* job,
                       int lv, int atk, int speed, int id) {
            MapleItemDef e;
            e.key = key; e.name = name; e.slot = "weapon"; e.weapon_type = wtype; e.job_req = job;
            e.level_req = lv; e.atk_bonus = atk; e.atk_speed_sec = speed;
            e.sellable = true; e.price = 0; e.item_id = id; e.shop = false;
            return e;
        };
        { // 紙製頭盔：全職業、無需求，全屬性+3
            MapleItemDef e;
            e.key = "arm_paper_helmet"; e.name = "紙製頭盔"; e.slot = "helmet";
            e.str_bonus = e.dex_bonus = e.int_bonus = e.luk_bonus = 3;
            e.sellable = true; e.price = 0; e.item_id = 96811; e.shop = false;
            items.push_back(e);
        }
        { // 殘暴炎魔頭盔：殘暴炎魔掉落，Lv100、全職業、無屬性需求，全屬性+15，可強化10次（見 maple_enh_max_slots）
            MapleItemDef e;
            e.key = "arm_flame_demon_helmet"; e.name = "殘暴炎魔頭盔"; e.slot = "helmet";
            e.level_req = 100;
            e.str_bonus = e.dex_bonus = e.int_bonus = e.luk_bonus = 15;
            e.sellable = true; e.price = 0; e.item_id = 96870; e.shop = false;
            items.push_back(e);
        }
        { // 混沌炎魔頭盔：殘暴炎魔 0.1% 掉落，Lv120、全職業、無屬性需求，全屬性+21，可強化10次（見 maple_enh_max_slots）
            MapleItemDef e;
            e.key = "arm_chaos_flame_demon_helmet"; e.name = "混沌炎魔頭盔"; e.slot = "helmet";
            e.level_req = 120;
            e.str_bonus = e.dex_bonus = e.int_bonus = e.luk_bonus = 21;
            e.sellable = true; e.price = 0; e.item_id = 96873; e.shop = false;
            items.push_back(e);
        }
        { // 奇型刀：匕首，限神偷、Lv90，攻擊120，需求 力量100／敏捷80／智力60
            MapleItemDef e = wpn("wpn_odd_knife", "奇型刀", "匕首", "dagger_kid", 90, 120, 45, 96812);
            e.str_req = 100; e.dex_req = 80; e.int_req = 60;
            items.push_back(e);
        }
        // 橡皮榔頭：大劍，限騎士、Lv90，攻擊85；騎士裝備時在「僧侶／祭司 ×1.5」的冒險地圖也吃得到加乘（見 maple_adv_region_job_mult）
        items.push_back(wpn("wpn_rubber_mallet", "橡皮榔頭", "大劍", "knight", 90, 85, 75, 96813));
        { // 竹刀：副武器，限十字軍，攻擊+20；主武器必須是紙劍，裝備後主屬性係數（武器係數）+1.0
            MapleItemDef e;
            e.key = "oh_bamboo_sword"; e.name = "竹刀"; e.slot = "offhand"; e.job_req = "crusader";
            e.atk_bonus = 20; e.offhand_main_key = "wpn_paper_sword"; e.primary_coef_bonus = 1.0;
            e.sellable = true; e.price = 0; e.item_id = 96814; e.shop = false;
            items.push_back(e);
        }
        // 紙劍：大劍，限十字軍，無等級／屬性需求，攻擊85
        items.push_back(wpn("wpn_paper_sword", "紙劍", "大劍", "crusader", 0, 85, 75, 96815));
        { // 桑拿服：套服，Lv77、全屬性需求40，全屬性+7，可強化7次（見 maple_enh_max_slots）
            MapleItemDef e;
            e.key = "arm_sauna_robe"; e.name = "桑拿服"; e.slot = "clothes"; e.level_req = 77;
            e.str_req = e.dex_req = e.int_req = e.luk_req = 40;
            e.str_bonus = e.dex_bonus = e.int_bonus = e.luk_bonus = 7;
            e.sellable = true; e.price = 0; e.item_id = 96816; e.shop = false;
            items.push_back(e);
        }
        { // 聖賢短杖：法杖，限祭司、Lv90，攻擊120，攻速較慢，需求幸運120
            MapleItemDef e = wpn("wpn_sage_wand", "聖賢短杖", "法杖", "bishop", 90, 120, 70, 96817);
            e.luk_req = 120;
            items.push_back(e);
        }
        { // 海神叉：弩，限弩弓手（含狙擊手）、Lv90、副屬性90，攻擊55，攻速較快
            MapleItemDef e = wpn("wpn_poseidon_fork", "海神叉", "弩", "crossbowman", 90, 55, 45, 96818);
            e.secondary_req = 90;
            items.push_back(e);
        }
        // 雜物（背包「其他 → 雜物」）：不能裝備、沒有用途，只能賣給系統或交易
        auto etc = [&](const char* key, const char* name, const char* desc, int id) {
            MapleItemDef e;
            e.key = key; e.name = name; e.slot = "material"; e.desc = desc;
            e.sellable = true; e.price = 0; e.item_id = id; e.shop = false;
            items.push_back(e);
        };
        etc("etc_fire_capsule",   "火炎膠囊",     "很燙的膠囊，也不能吃，也不能裝備，不知道有啥用處", 96819);
        etc("etc_frost_capsule",  "冰霜膠囊",     "很冰的膠囊，也不能吃，也不能裝備，不知道有啥用處", 96820);
        etc("etc_poison_shroom",  "毒之菇",       "很毒的蘑菇，食用後似乎會死亡，也不能裝備，不知道有啥用處", 96821);
        etc("etc_hunter_hat",     "獵人毛帽",     "很保暖的毛帽，但完全不知道有什麼用，甚至覺得他不該出現在這裡，也不能裝備", 96822);
        etc("etc_rusty_star",     "生鏽的日飛鏢", "生鏽前很銳利，但完全不知道有什麼用，甚至覺得他不該出現在這裡，也不能裝備", 96823);
        etc("etc_nameless_sword", "無名劍",       "不知道是誰的劍，也不知道是什麼用處，甚至覺得他不該出現在這裡，也不能裝備", 96824);
        etc("etc_cube_essence",   "方塊濃縮液",   "方塊水靈身上濃縮出來的液體，要在方塊水靈之地待滿一整天才拿得到，目前還不知道有什麼用處", 96826);
        etc("etc_holy_whip",      "聖光鞭子",     "散發神聖的氣息，似乎可以用來管教奴隸，但完全不知道有什麼用，甚至覺得他不該出現在這裡，也不能裝備", 96825);
        // 技能書：消耗品，解鎖對應技能才能投入點數（四轉技能，見 MAPLE_SKILL_BOOKS）。母書解鎖到10級(或該技能滿級)；
        // 女神祝福另外有15/20級的進階書，使用時有成功率，失敗不會扣點數也不會損失已解鎖的等級，只是這次沒升級上限。
        etc("etc_book_divine_strike",   "鬼神之擊母書",   "解鎖「鬼神之擊」技能，可以投入點數", 96827);
        etc("etc_book_final_velocity",  "最終極速母書",   "解鎖「最終極速」技能，可以投入點數", 96828);
        etc("etc_book_xbow_snipe",      "烈炎神狙母書",   "解鎖「烈炎神狙」技能，可以投入點數", 96829);
        etc("etc_book_burst",           "鬥氣爆發母書",   "解鎖「鬥氣爆發」技能，可以投入點數", 96830);
        etc("etc_book_poison_kill",     "飛毒殺母書",     "解鎖「飛毒殺」技能，可以投入點數（夜使者／暗夜行者共用同一本，飛毒殺+是另一本）", 96831);
        etc("etc_book_retreat_plus",    "戰場脫離+母書", "解鎖「戰場脫離+」技能，可以投入點數", 96832);
        etc("etc_book_crit_eye",        "會心之眼母書",   "解鎖「會心之眼」技能，可以投入點數", 96833);
        etc("etc_book_deathmark",       "閃索命母書",     "解鎖「閃。索命」技能，可以投入點數", 96834);
        etc("etc_book_descent",         "英雄降臨母書",   "解鎖「英雄降臨」技能，可以投入點數", 96835);
        etc("etc_book_reload",          "換彈加速母書",   "解鎖「換彈加速」技能，可以投入點數", 96836);
        etc("etc_book_ranger_snipe",    "冰霜射擊母書",   "解鎖「冰霜射擊」技能，可以投入點數", 96837);
        etc("etc_book_dance",           "無雙劍舞母書",   "解鎖「無雙劍舞」技能，可以投入點數", 96838);
        etc("etc_book_shield_mastery",  "盾防精通母書",   "解鎖「盾防精通」技能，可以投入點數", 96839);
        etc("etc_book_holy_enchant",    "聖光附魔母書",   "解鎖「聖光附魔」技能，可以投入點數（目前還沒有掉落來源）", 96840);
        etc("etc_book_shockwave",       "騎士衝擊波母書", "解鎖「騎士衝擊波」技能，可以投入點數（目前還沒有掉落來源）", 96841);
        etc("etc_book_god_blessing",    "女神祝福母書",   "解鎖「女神祝福」技能，可以投入點數到10級", 96842);
        etc("etc_book_god_blessing15",  "女神祝福書(15)", "使用後有機率將「女神祝福」上限從10級提升到15級，成功率55%，失敗不會有任何損失", 96843);
        etc("etc_book_god_blessing20",  "女神祝福書(20)", "使用後有機率將「女神祝福」上限從15級提升到20級，成功率30%，失敗不會有任何損失", 96844);
        etc("etc_book_resist_hell",     "抗擊地獄母書",   "解鎖「抗擊地獄」技能，可以投入點數（目前還沒有掉落來源）", 96845);
        etc("etc_book_firestorm",       "火焰風暴母書",   "解鎖「火焰風暴」技能，可以投入點數（目前還沒有掉落來源）", 96846);
        etc("etc_book_lightning_needle","雷針母書",       "解鎖「雷針」技能，可以投入點數（目前還沒有掉落來源）", 96847);
        etc("etc_book_freeze",          "凝冰結凍母書",   "解鎖「凝冰結凍」技能，可以投入點數（目前還沒有掉落來源）", 96848);
        etc("etc_book_wrath",           "天怒母書",       "解鎖「天怒」技能，可以投入點數到10級（目前還沒有掉落來源）", 96849);
        etc("etc_book_purify",          "感化蒼生母書",   "解鎖「感化蒼生」技能，可以投入點數（目前還沒有掉落來源）", 96850);
        etc("etc_book_revive",          "復甦之光母書",   "解鎖「復甦之光」技能，可以投入點數（目前還沒有掉落來源）", 96851);
        etc("etc_book_bishop_shield",   "聖盾護鎧母書",   "解鎖「聖盾護鎧」技能，可以投入點數（目前還沒有掉落來源）", 96852);
        etc("etc_book_grace",           "聖靈祈禱母書",   "解鎖「聖靈祈禱」技能，可以投入點數（目前還沒有掉落來源）", 96853);
        etc("etc_book_triple",          "三飛閃母書",     "解鎖「三飛閃」技能，可以投入點數到10級（目前還沒有掉落來源）", 96854);
        etc("etc_book_taunt",           "挑釁母書",       "解鎖「挑釁」技能，可以投入點數（夜使者／暗夜行者共用同一本）", 96855);
        etc("etc_book_invis",           "無形標母書",     "解鎖「無形標」技能，可以投入點數（目前還沒有掉落來源）", 96857);
        etc("etc_book_fatal",           "致命暗殺母書",   "解鎖「致命暗殺」技能，可以投入點數（蝮蛇／暗夜行者共用同一本）", 96859);
        etc("etc_book_toxin",           "淬毒母書",       "解鎖「淬毒」技能，可以投入點數（目前還沒有掉落來源）", 96860);
        etc("etc_book_poisonplus",      "飛毒殺+母書",    "解鎖「飛毒殺+」技能，可以投入點數（目前還沒有掉落來源）", 96861);
        etc("etc_book_rain",            "毒雨母書",       "解鎖「毒雨」技能，可以投入點數（目前還沒有掉落來源）", 96862);
        etc("etc_book_followup",        "補刀母書",       "解鎖「補刀」技能，可以投入點數", 96865);
        etc("etc_book_wrath15",         "天怒書(15)",     "使用後有機率將「天怒」上限從10級提升到15級，成功率55%，失敗不會有任何損失（目前還沒有掉落來源）", 96867);
        etc("etc_book_wrath20",         "天怒書(20)",     "使用後有機率將「天怒」上限從15級提升到20級，成功率30%，失敗不會有任何損失（目前還沒有掉落來源）", 96868);
        etc("etc_book_triple15",        "三飛閃書(15)",   "使用後有機率將「三飛閃」上限從10級提升到15級，成功率55%，失敗不會有任何損失（目前還沒有掉落來源）", 96869);
        return items;
    }();
    return v;
}
#define MAPLE_ITEMS maple_items()

static const int MAPLE_ATK_SPEED_DEFAULT_SEC = 60; // 未裝備武器時的預設攻速（普通）

// ─── 卷軸商店 ───────────────────────────────────────────────────────────────
// 目前只做「販售」，用瘋幣購買。卷軸的實際使用（強化裝備）邏輯在 maple.h。

struct MapleScrollDef {
    std::string key, name;
    int         rate;        // 成功率 %
    int64_t     price;       // 瘋幣
    std::string applies_to;  // 顯示用：適用的部位／武器類型
    int         primary_bonus   = 0; // 主屬性
    int         secondary_bonus = 0; // 副屬性
    int         atk_bonus       = 0; // 攻擊力
    int         item_id         = 0; // 交易用數字ID
    int         explode_pct     = 0; // 詛咒卷軸專用：失敗中有這麼多%機率裝備直接爆炸消失（0＝一般卷軸，失敗只是沒效果）
    bool        shop            = true; // 是否顯示在卷軸商店（false＝不上架，只能用其他方式取得，仍可交易/使用）
    bool        restore_slot    = false; // 純白卷軸專用：只能用在「已有強化失敗紀錄」的裝備，不佔用強化次數上限，成功時歸還1次已使用次數
    int         str_bonus = 0, dex_bonus = 0, int_bonus = 0, luk_bonus = 0; // 「全屬性」卷軸專用：不分職業，四維各自加
    bool        is_curse_shield = false; // 詛咒保護卷專用：可用在任何裝備上，不佔用強化次數上限，套用後裝備進入保護狀態，
                                          // 下一次本該因詛咒卷爆炸時會被擋下來（裝備不消失），保護用掉後失效
    bool        is_flame_orb = false;    // 炎珠專用：只能用在殘暴炎魔頭盔／混沌炎魔頭盔，會消耗1次卷軸使用次數，
                                          // 力量／敏捷／智力／幸運四個屬性各自隨機 +6 ~ -2（累加在強化實例上）
};

static const std::vector<MapleScrollDef> MAPLE_SCROLLS = {
    // 防具
    {"sc_armor_main100", "頭盔／套服／鞋子 主屬性卷軸 100%", 100,  5000, "頭盔／套服／鞋子", 2, 0, 0, 96501},
    {"sc_glove_sec100",  "手套 副屬性卷軸 100%",             100,  3000, "手套",             0, 3, 0, 96502},
    {"sc_glove_atk100",  "手套 攻擊力卷軸 100%",             100, 20000, "手套",             0, 1, 1, 96503},
    {"sc_earring_ms100", "耳環 主副屬性卷軸 100%",           100, 10000, "耳環",             1, 2, 0, 96504},
    {"sc_earring_ms20",  "耳環 主副屬性卷軸 20%",            20,  50000, "耳環",             3, 5, 0, 96505},
    // 耳環主副屬性卷軸60%：介於100%(+1,+2)與20%(+3,+5)之間（不上架商店）
    {"sc_earring60", "耳環主副屬性卷軸 60%", 60, 25000, "耳環", 2, 3, 0, 96550, 0, false},
    // 耳環攻擊力卷軸系列（藍色蘑菇王掉落，不上架商店）
    {"sc_earring_atk100",      "耳環攻擊卷軸 100%",   100, 15000, "耳環", 0, 0, 1, 96571, 0,  false},
    {"sc_earring_atk_curse80", "耳環攻擊詛咒卷軸 80%", 80, 35000, "耳環", 0, 0, 2, 96572, 10, false},
    {"sc_earring_atk60",       "耳環攻擊卷軸 60%",    60, 22000, "耳環", 0, 0, 2, 96573, 0,  false},
    // 頭盔／鞋子／套服 主屬性卷軸60%：主屬性+5（樹妖王掉落，不上架商店）
    {"sc_helmet60",  "頭盔主屬性卷軸 60%", 60, 20000, "頭盔", 5, 0, 0, 96534, 0, false},
    {"sc_shoes60",   "鞋子主屬性卷軸 60%", 60, 20000, "鞋子", 5, 0, 0, 96535, 0, false},
    {"sc_clothes60", "套服主屬性卷軸 60%", 60, 20000, "套服", 5, 0, 0, 96536, 0, false},
    // 頭盔/套服/鞋子 主屬性卷軸20%：主屬性+8（不上架商店）
    {"sc_helmet20",  "頭盔主屬性卷軸 20%", 20, 55000, "頭盔", 8, 0, 0, 96551, 0, false},
    {"sc_shoes20",   "鞋子主屬性卷軸 20%", 20, 55000, "鞋子", 8, 0, 0, 96552, 0, false},
    {"sc_clothes20", "套服主屬性卷軸 20%", 20, 55000, "套服", 8, 0, 0, 96553, 0, false},
    // 頭盔/套服/鞋子 主屬性詛咒卷軸50%：效果等同20%，50%成功／25%失敗／25%爆炸（不上架商店）
    {"sc_helmet_curse50",  "頭盔主屬性詛咒卷軸 50%", 50, 47000, "頭盔", 8, 0, 0, 96554, 25, false},
    {"sc_shoes_curse50",   "鞋子主屬性詛咒卷軸 50%", 50, 47000, "鞋子", 8, 0, 0, 96555, 25, false},
    {"sc_clothes_curse50", "套服主屬性詛咒卷軸 50%", 50, 47000, "套服", 8, 0, 0, 96556, 25, false},
    // 頭盔主屬性詛咒卷軸30%：主屬性+10，30%成功／35%失敗／35%爆炸（殘暴炎魔掉落，不上架商店）
    {"sc_helmet_curse30",  "頭盔主屬性詛咒卷軸 30%", 30, 80000, "頭盔", 10, 0, 0, 96871, 35, false},
    // 武器（各武器類型專屬）
    {"sc_wpn_staff",   "法杖 攻擊力卷軸 100%", 100, 7000, "法杖", 1, 0, 1, 96506},
    {"sc_wpn_claw",    "拳套 攻擊力卷軸 100%", 100, 7000, "拳套", 1, 0, 1, 96507},
    {"sc_wpn_dagger",  "匕首 攻擊力卷軸 100%", 100, 7000, "匕首", 1, 0, 1, 96508},
    {"sc_wpn_bow",     "弓 攻擊力卷軸 100%",   100, 7000, "弓",   1, 0, 1, 96509},
    {"sc_wpn_xbow",    "弩 攻擊力卷軸 100%",   100, 7000, "弩",   1, 0, 1, 96510},
    {"sc_wpn_gsword",  "大劍 攻擊力卷軸 100%", 100, 7000, "大劍", 1, 0, 1, 96511},
    {"sc_wpn_rod",     "棒子 攻擊力卷軸 100%", 100, 5000, "棒子", 5, 0, 3, 96514},
    // 武器（除了棒子）60% 攻擊力卷軸：攻擊+2、主屬性+3（不上架商店，另外取得）
    {"sc_wpn_staff60",   "法杖 攻擊力卷軸 60%", 60, 12000, "法杖", 3, 0, 2, 96515, 0, false},
    {"sc_wpn_claw60",    "拳套 攻擊力卷軸 60%", 60, 12000, "拳套", 3, 0, 2, 96516, 0, false},
    {"sc_wpn_dagger60",  "匕首 攻擊力卷軸 60%", 60, 12000, "匕首", 3, 0, 2, 96517, 0, false},
    {"sc_wpn_bow60",     "弓 攻擊力卷軸 60%",   60, 12000, "弓",   3, 0, 2, 96518, 0, false},
    {"sc_wpn_xbow60",    "弩 攻擊力卷軸 60%",   60, 12000, "弩",   3, 0, 2, 96519, 0, false},
    {"sc_wpn_gsword60",  "大劍 攻擊力卷軸 60%", 60, 12000, "大劍", 3, 0, 2, 96520, 0, false},
    // 武器（除了棒子）20% 攻擊力卷軸：攻擊+5、主屬性+5、副屬性+1（不上架商店，另外取得）
    {"sc_wpn_staff20",   "法杖 攻擊力卷軸 20%", 20, 45000, "法杖", 5, 1, 5, 96523, 0, false},
    {"sc_wpn_claw20",    "拳套 攻擊力卷軸 20%", 20, 45000, "拳套", 5, 1, 5, 96524, 0, false},
    {"sc_wpn_dagger20",  "匕首 攻擊力卷軸 20%", 20, 45000, "匕首", 5, 1, 5, 96525, 0, false},
    {"sc_wpn_bow20",     "弓 攻擊力卷軸 20%",   20, 45000, "弓",   5, 1, 5, 96526, 0, false},
    {"sc_wpn_xbow20",    "弩 攻擊力卷軸 20%",   20, 45000, "弩",   5, 1, 5, 96527, 0, false},
    {"sc_wpn_gsword20",  "大劍 攻擊力卷軸 20%", 20, 45000, "大劍", 5, 1, 5, 96528, 0, false},
    // 耳環詛咒卷軸：效果等同耳環主副屬性卷軸20%，但機率是 50%成功／25%失敗／25%爆炸（裝備直接消失）（不上架商店，另外取得）
    {"sc_earring_curse50", "耳環詛咒卷軸 50%", 50, 40000, "耳環", 3, 5, 0, 96531, 25, false},
    // 棒子攻擊力詛咒卷軸：50%成功／25%失敗／25%爆炸（裝備直接消失），攻擊+10、主屬性+12、副屬性+5（樹妖王掉落，不上架商店）
    {"sc_wpn_rod_curse50", "棒子攻擊力詛咒卷軸 50%", 50, 60000, "棒子", 12, 5, 10, 96532, 25, false},
    // 棒子攻擊力卷軸60%：攻擊+5、主屬性+8（樹妖王掉落，不上架商店）
    {"sc_wpn_rod60", "棒子攻擊力卷軸 60%", 60, 25000, "棒子", 8, 0, 5, 96533, 0, false},
    // 武器詛咒卷軸50%（除了棒子，每種一張）：效果等同該武器20%卷軸，50%成功／25%失敗／25%爆炸（裝備直接消失）（不上架商店）
    {"sc_wpn_staff_curse50",  "法杖攻擊力詛咒卷軸 50%", 50, 40000, "法杖", 5, 1, 5, 96537, 25, false},
    {"sc_wpn_claw_curse50",   "拳套攻擊力詛咒卷軸 50%", 50, 40000, "拳套", 5, 1, 5, 96538, 25, false},
    {"sc_wpn_dagger_curse50", "匕首攻擊力詛咒卷軸 50%", 50, 40000, "匕首", 5, 1, 5, 96539, 25, false},
    {"sc_wpn_bow_curse50",    "弓攻擊力詛咒卷軸 50%",   50, 40000, "弓",   5, 1, 5, 96540, 25, false},
    {"sc_wpn_xbow_curse50",   "弩攻擊力詛咒卷軸 50%",   50, 40000, "弩",   5, 1, 5, 96541, 25, false},
    {"sc_wpn_gsword_curse50", "大劍攻擊力詛咒卷軸 50%", 50, 40000, "大劍", 5, 1, 5, 96542, 25, false},
    // 純白武器/裝備卷軸：任何「有強化失敗紀錄」的武器/其他裝備都能用，不佔強化次數上限，
    // 失敗必定爆炸（沒有「純失敗」的中間結果，explode_pct = 100-成功率）
    {"sc_wpn_purewhite50",   "純白武器卷軸 50%", 50, 700000, "大劍／法杖／拳套／匕首／弩／弓", 0, 0, 0, 96548, 50, true, true},
    {"sc_equip_purewhite50", "純白裝備卷軸 50%", 50, 500000, "耳環／戒指／項鍊／頭盔／手套／套服／鞋子", 0, 0, 0, 96549, 50, true, true},
    {"sc_wpn_purewhite70",   "純白武器卷軸 70%", 70, 1200000, "大劍／法杖／拳套／匕首／弩／弓", 0, 0, 0, 96565, 30, false, true},
    {"sc_equip_purewhite70", "純白裝備卷軸 70%", 70, 900000, "耳環／戒指／項鍊／頭盔／手套／套服／鞋子", 0, 0, 0, 96566, 30, false, true},
    // 潔白武器/裝備卷軸：跟純白一樣只能用在「有強化失敗紀錄」的裝備、不佔強化次數上限，
    // 差別是失敗不會爆炸（explode_pct=0，純粹只是沒歸還次數、卷軸白用掉）
    {"sc_wpn_cleanwhite10",   "潔白武器卷軸 10%", 10, 150000, "大劍／法杖／拳套／匕首／弩／弓", 0, 0, 0, 96567, 0, false, true},
    {"sc_equip_cleanwhite10", "潔白裝備卷軸 10%", 10, 100000, "耳環／戒指／項鍊／頭盔／手套／套服／鞋子", 0, 0, 0, 96568, 0, false, true},
    {"sc_wpn_cleanwhite15",   "潔白武器卷軸 15%", 15, 220000, "大劍／法杖／拳套／匕首／弩／弓", 0, 0, 0, 96569, 0, false, true},
    {"sc_equip_cleanwhite15", "潔白裝備卷軸 15%", 15, 150000, "耳環／戒指／項鍊／頭盔／手套／套服／鞋子", 0, 0, 0, 96570, 0, false, true},
    // 詛咒保護卷：可用在任何裝備上（不佔用強化次數上限），套用後裝備進入「保護」狀態；
    // 下一次本該因詛咒卷爆炸時會被這個保護擋下來（裝備不會消失），保護用掉後失效。不上架商店，黑輪王50%掉落。
    {"sc_curse_shield", "詛咒保護卷", 100, 150000, "任何裝備", 0, 0, 0, 96803, 0, false, false, 0, 0, 0, 0, true},
    // 炎珠：特殊商店用 15 個炎魔硬幣兌換（女神使徒商店），殘暴炎魔 10% 掉落，只能用在殘暴炎魔頭盔／混沌炎魔頭盔，
    // 會消耗 1 次卷軸使用次數，力量／敏捷／智力／幸運四個屬性各自隨機 +6 ~ -2，不上架卷軸商店
    {"sc_flame_orb", "炎珠", 100, 0, "殘暴炎魔頭盔／混沌炎魔頭盔", 0, 0, 0, 96875, 0, false, false, 0, 0, 0, 0, false, true},
    // 克雷賽爾系列（克雷塞爾莊園1／2掉落，不上架商店）：
    // 武器強化卷10%：攻擊+7、主屬性+10；裝備強化卷10%：攻擊+1、主屬性+5；
    // 潔白卷25%：跟潔白武器/裝備卷一樣只能用在有強化失敗紀錄的裝備、不佔次數上限，但武器跟裝備都能用。
    {"sc_kressel_wpn10",       "克雷賽爾武器強化卷軸 10%", 10, 0, "大劍／法杖／拳套／匕首／弩／弓", 10, 0, 7, 96808, 0, false},
    {"sc_kressel_equip10",     "克雷賽爾裝備強化卷軸 10%", 10, 0, "耳環／戒指／項鍊／頭盔／手套／套服／鞋子", 5, 0, 1, 96809, 0, false},
    {"sc_kressel_cleanwhite25", "克雷賽爾潔白卷軸 25%", 25, 0,
     "大劍／法杖／拳套／匕首／弩／弓／耳環／戒指／項鍊／頭盔／手套／套服／鞋子", 0, 0, 0, 96810, 0, false, true},
    // 手套攻擊卷軸60%：攻擊+3、主屬性+5、副屬性+1（不上架商店）
    {"sc_glove_atk60", "手套攻擊卷軸 60%", 60, 18000, "手套", 5, 1, 3, 96543, 0, false},
    // 手套攻擊卷軸20%：攻擊+5、主屬性+8、副屬性+5（不上架商店）
    {"sc_glove_atk20", "手套攻擊卷軸 20%", 20, 50000, "手套", 8, 5, 5, 96544, 0, false},
    // 手套攻擊詛咒卷軸50%：效果等同手套攻擊卷軸20%，50%成功／25%失敗／25%爆炸（裝備直接消失）（不上架商店）
    {"sc_glove_atk_curse50", "手套攻擊詛咒卷軸 50%", 50, 42000, "手套", 8, 5, 5, 96545, 25, false},
    // 手套副屬性卷軸60%：副屬性+8（不上架商店）
    {"sc_glove_sec60", "手套副屬性卷軸 60%", 60, 15000, "手套", 0, 8, 0, 96546, 0, false},
    // 手套副屬性卷軸20%：副屬性+15（不上架商店）
    {"sc_glove_sec20", "手套副屬性卷軸 20%", 20, 40000, "手套", 0, 15, 0, 96547, 0, false},
    // 手套副屬性詛咒卷軸50%：效果等同副屬性20%，50%成功／25%失敗／25%爆炸（裝備直接消失）（不上架商店）
    {"sc_glove_sec_curse50", "手套副屬性詛咒卷軸 50%", 50, 34000, "手套", 0, 15, 0, 96557, 25, false},
    // 項鍊全屬性卷軸：力/敏/智/幸 四維各自加，不分職業（冰雪狼王掉落，不上架商店）
    // 20%版額外多給主屬性+2（用 primary_bonus 欄位，會依穿戴者職業對應到對的那個屬性）
    {"sc_necklace100", "項鍊全屬性卷軸 100%", 100, 15000, "項鍊", 0, 0, 0, 96558, 0, false, false, 1, 1, 1, 1},
    {"sc_necklace60",  "項鍊全屬性卷軸 60%",  60, 40000, "項鍊", 0, 0, 0, 96559, 0, false, false, 3, 3, 3, 3},
    {"sc_necklace20",  "項鍊全屬性卷軸 20%",  20, 90000, "項鍊", 2, 0, 0, 96560, 0, false, false, 5, 5, 5, 5},
    // 項鍊全屬性詛咒卷軸50%：效果等同項鍊全屬性卷軸20%，50%成功／25%失敗／25%爆炸（黑輪王掉落，不上架商店）
    {"sc_necklace_curse50", "項鍊全屬性詛咒卷軸 50%", 50, 80000, "項鍊", 2, 0, 0, 96802, 25, false, false, 5, 5, 5, 5},
    // 戒指卷軸（西格諾斯掉落，不上架商店）：主屬性卷軸實際效果是全屬性（力/敏/智/幸各自加，不分職業）
    {"sc_ring60",           "戒指主屬性卷軸 60%",     60, 40000, "戒指", 0, 0, 0, 96561, 0,  false, false, 4, 4, 4, 4},
    {"sc_ring_curse50",     "戒指主屬性詛咒卷軸 50%", 50, 80000, "戒指", 0, 0, 0, 96562, 25, false, false, 8, 8, 8, 8},
    {"sc_ring_atk60",       "戒指攻擊卷軸 60%",       60, 40000, "戒指", 0, 0, 2, 96563, 0,  false},
    {"sc_ring_atk_curse50", "戒指攻擊詛咒卷軸 50%",   50, 80000, "戒指", 0, 0, 4, 96564, 25, false},
};

// ─── 陣營系統 ─────────────────────────────────────────────────────────────────
// 五大陣營，玩家可任選一個加入；退出後保留該陣營的等級/經驗，之後回鍋接續。
// 陣營經驗值目前還沒有接來源（先建架構），等級/經驗公式已經定案。

struct MapleFactionDef { std::string key, name; };
static const std::vector<MapleFactionDef> MAPLE_FACTIONS = {
    {"mushroom_baby",     "菇菇寶貝"},
    {"water_spirit",      "綠水靈"},
    {"three_eye_octopus", "三眼章魚"},
    {"star_pixie",        "星光精靈"},
    {"stone_ball",        "石球"},
};
static const int64_t MAPLE_FACTION_JOIN_FEE  = 50000; // 入陣營費
static const int64_t MAPLE_FACTION_LEAVE_FEE = 50000; // 退陣營費

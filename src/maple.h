#pragma once
#include "monster.h"
#include "maple_items.h"
#include "bulls_cows.h"
#include <string>
#include <vector>
#include <cmath>
#include <random>

// ─── 楓之谷世界：養成系統 ───────────────────────────────────────────────────
// 每位玩家都有一個獨立的楓之谷角色（等級／經驗值／瘋幣／能力值／職業）。
// 瘋幣與經驗值都獨立於現有的籌碼／寵物系統之外，是這個養成系統自己的一套經濟。
// 經驗值取得方式另外規劃中，這裡先只提供角色資料、升級曲線、能力值分配與轉職。

// ─── 升級曲線 ───────────────────────────────────────────────────────────────
// 第1~30級（升到第2~31級）所需經驗值為固定表；第31級起每級是前一級的1.05倍。
// 等級上限暫定70。

static const std::vector<int64_t> MAPLE_EXP_TABLE = {
    15, 34, 57, 92, 135, 372, 560, 840, 1242, 1716,
    2360, 3216, 4200, 5460, 7050, 8840, 11040, 13716, 16680, 20216,
    24402, 28980, 34320, 40512, 47216, 54900, 63666, 73080, 83720, 95700,
};
static const int MAPLE_LEVEL_CAP = 160;

// 新手加成：角色等級未滿此值時，升級所需經驗打 1/MAPLE_ROOKIE_EXP_MULT 折
// （不是把囤積的經驗 ×4，避免玩家故意卡等級不領、囤一大包 4 倍經驗的漏洞——
//   折扣是逐級套用的，只有「真的把角色從目前等級推到 10 級」的那幾級才享折扣，超過 10 級的部分全額）
static const int    MAPLE_ROOKIE_EXP_LEVEL = 10;
static const double MAPLE_ROOKIE_EXP_MULT  = 4.0;

static int64_t maple_exp_to_next_raw(int level) {
    if (level < 1) level = 1;
    if (level <= (int)MAPLE_EXP_TABLE.size()) return MAPLE_EXP_TABLE[level - 1];
    double v = (double)MAPLE_EXP_TABLE.back();
    for (int lv = (int)MAPLE_EXP_TABLE.size() + 1; lv <= level; lv++) v *= 1.05;
    return (int64_t)llround(v);
}

// 從 level 升到下一級「實際」需要的經驗（含新手折扣）——顯示與結算都用這個
static int64_t maple_exp_to_next(int level) {
    int64_t need = maple_exp_to_next_raw(level);
    if (level < MAPLE_ROOKIE_EXP_LEVEL)
        need = std::max((int64_t)1, (int64_t)llround(need / MAPLE_ROOKIE_EXP_MULT));
    return need;
}

// 目前是否還在吃新手加成（給 UI 顯示提示用）
static double maple_exp_mult(const MapleCharacter& c) {
    return c.level < MAPLE_ROOKIE_EXP_LEVEL ? MAPLE_ROOKIE_EXP_MULT : 1.0;
}

// ─── 限時經驗活動：目前是否生效、生效時的倍率（只影響冒險經驗值）────────────────
static double maple_exp_event_mult() {
    return (maple_exp_event.until > time(nullptr)) ? maple_exp_event.mult : 1.0;
}
// 這個角色（依等級）目前吃到的活動倍率；沒有活動＝1
static double maple_exp_event_mult_for(const MapleCharacter& c) {
    return (maple_exp_event.until > time(nullptr)) ? exp_tier_mult(maple_exp_event.tiers, maple_exp_event.mult, c.level) : 1.0;
}
// 顯示用：把倍率印成乾淨的數字（2 不印成 2.00，2.5 就印 2.5）
static std::string maple_fmt_num(double v) {
    char buf[32]; snprintf(buf, sizeof(buf), "%.2f", v);
    std::string s(buf);
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s;
}

// ─── 陣營系統 ─────────────────────────────────────────────────────────────────
// 五大陣營任選一個加入；等級/經驗是「全服共用」的陣營狀態（不分玩家），加入/退出不影響陣營本身的進度。
// 經驗來源：① 角色（楓之谷世界）每升一級，所屬陣營 +該等級點經驗；② 突襲首領結算成功，每個參戰者的陣營各自 +首領設定的經驗值；③ 玩家捐贈。
// 統帥：陣營成員互相投票，得票最多者是統帥；陣營每升一級 +1 陣營技能點，由統帥自由分配到「攻擊力／經驗加成／瘋幣加成」三種效果，只在冒險中生效。

// 特定伺服器只能加入指定陣營（在該伺服器按「加入／改選」時檢查；已經在其他陣營的人不受影響）
static const std::map<uint64_t, std::set<std::string>> MAPLE_FACTION_GUILD_ALLOWED = {
    {1392583413717930174ULL, {"star_pixie", "stone_ball"}},
};
static bool maple_faction_allowed_in_guild(const std::string& key, uint64_t gid) {
    auto it = MAPLE_FACTION_GUILD_ALLOWED.find(gid);
    return it == MAPLE_FACTION_GUILD_ALLOWED.end() || it->second.count(key) > 0;
}
static const MapleFactionDef* maple_find_faction(const std::string& key) {
    for (auto& f : MAPLE_FACTIONS) if (f.key == key) return &f;
    return nullptr;
}
// 陣營等級 L 升到 L+1 所需經驗：Lv0 是 500，每升一級 ×1.05
static int64_t maple_faction_exp_to_next(int level) {
    return (int64_t)llround(500.0 * std::pow(1.05, level));
}
static MapleFactionState maple_faction_state_of(const std::string& key) {
    if (key.empty()) return MapleFactionState{};
    auto it = maple_faction_state.find(key);
    return it != maple_faction_state.end() ? it->second : MapleFactionState{};
}
// 套用陣營經驗值並處理連續升級，回傳升了幾級；呼叫前需持有 data_mutex（跟操作 maple_data 同一把鎖）
static const int MAPLE_FACTION_MAX_LEVEL = 45; // 陣營等級上限
static const int MAPLE_FACTION_MAX_PTS   = 15; // 攻擊／經驗／瘋幣 每一項最多分配幾點
static int maple_faction_apply_exp(const std::string& faction_key, int64_t exp_gain) {
    if (faction_key.empty() || exp_gain <= 0) return 0;
    MapleFactionState& st = maple_faction_state[faction_key];
    if (st.level >= MAPLE_FACTION_MAX_LEVEL) { st.exp = 0; return 0; } // 滿級不再累積經驗
    st.exp += exp_gain;
    int levels = 0;
    while (st.level < MAPLE_FACTION_MAX_LEVEL && st.exp >= maple_faction_exp_to_next(st.level)) {
        st.exp -= maple_faction_exp_to_next(st.level);
        st.level++;
        levels++;
    }
    if (st.level >= MAPLE_FACTION_MAX_LEVEL) st.exp = 0;
    return levels;
}
// 呼叫前需持有 data_mutex
static int maple_faction_member_count_locked(const std::string& key) {
    if (key.empty()) return 0;
    int n = 0;
    for (auto& [uid, c] : maple_data) if (c.faction_key == key) n++;
    return n;
}
// 統帥＝陣營成員裡得票最多的人（票只算「投票者跟被投者都還是該陣營成員」的部分）；沒人得票就是 0（尚未選出）
// 平手時取uid較小者，確保每次算出來的結果都一樣。呼叫前需持有 data_mutex
static dpp::snowflake maple_faction_commander_locked(const std::string& key) {
    if (key.empty()) return 0;
    std::map<dpp::snowflake, int> tally;
    for (auto& [uid, c] : maple_data) {
        if (c.faction_key != key || c.faction_vote_for == 0) continue;
        tally[c.faction_vote_for]++;
    }
    dpp::snowflake best = 0; int best_votes = 0;
    for (auto& [uid, c] : maple_data) {
        if (c.faction_key != key) continue; // 候選人必須還是該陣營成員
        auto it = tally.find(uid);
        int v = it != tally.end() ? it->second : 0;
        if (v > best_votes) { best = uid; best_votes = v; }
    }
    return best;
}
static int maple_faction_commander_votes_locked(const std::string& key, dpp::snowflake commander) {
    if (key.empty() || commander == 0) return 0;
    int n = 0;
    for (auto& [uid, c] : maple_data) if (c.faction_key == key && c.faction_vote_for == commander) n++;
    return n;
}
// 陣營技能點：每升一級+1點，總點數就是陣營等級；統帥自由分配到下面三個桶子
static int maple_faction_spent_pts(const MapleFactionState& st) { return st.atk_pts + st.exp_pts + st.coin_pts; }
static int maple_faction_unspent_pts(const MapleFactionState& st) { return st.level - maple_faction_spent_pts(st); }
// 以下三個只在「冒險」中生效，每點 +1攻擊力／+1%經驗／+1%瘋幣
static int maple_faction_atk_bonus(const MapleCharacter& c) {
    if (c.faction_key.empty()) return 0;
    return maple_faction_state_of(c.faction_key).atk_pts;
}
static double maple_faction_exp_bonus_pct(const MapleCharacter& c) {
    if (c.faction_key.empty()) return 0.0;
    return (double)maple_faction_state_of(c.faction_key).exp_pts;
}
static double maple_faction_coin_bonus_pct(const MapleCharacter& c) {
    if (c.faction_key.empty()) return 0.0;
    return (double)maple_faction_state_of(c.faction_key).coin_pts;
}

// 套用經驗值並處理連續升級（升級不直接加能力值，改用可分配點數），回傳升了幾級。
// 每升一級，所屬陣營（如果有加入）跟著 +該等級點陣營經驗值。
static int maple_apply_exp(MapleCharacter& c, int64_t exp_gain) {
    c.exp += exp_gain;
    int levels = 0;
    while (c.level < MAPLE_LEVEL_CAP && c.exp >= maple_exp_to_next(c.level)) {
        c.exp -= maple_exp_to_next(c.level);
        c.level++;
        levels++;
        maple_faction_apply_exp(c.faction_key, c.level); // 升到第N級，陣營+N經驗
    }
    return levels;
}

// ─── 能力值分配 ─────────────────────────────────────────────────────────────
// 基礎每項能力值 4 點，每升一級可自由分配 5 點。

static int maple_total_ap(const MapleCharacter& c) { return (c.level - 1) * 5 + c.bonus_ap; }
static int maple_spent_ap(const MapleCharacter& c) {
    return (c.str_stat - 4) + (c.dex_stat - 4) + (c.int_stat - 4) + (c.luk_stat - 4);
}
static int maple_unspent_ap(const MapleCharacter& c) { return maple_total_ap(c) - maple_spent_ap(c); }

// 自己分配的能力值（基礎4 + 已投入點數）
static int maple_stat_alloc(const MapleCharacter& c, const std::string& stat) {
    if (stat == "str") return c.str_stat;
    if (stat == "dex") return c.dex_stat;
    if (stat == "int") return c.int_stat;
    return c.luk_stat;
}
static std::string maple_stat_name(const std::string& stat) {
    if (stat == "str") return "力量";
    if (stat == "dex") return "敏捷";
    if (stat == "int") return "智力";
    return "幸運";
}

// ─── 職業定義 ───────────────────────────────────────────────────────────────
// tier 0=初心者／1=一轉／2=二轉。攻擊力算法：(主屬性係數*主屬性 + 副屬性係數*副屬性) × 基礎攻擊力

struct MapleJobDef {
    std::string key, name, parent;
    int tier;
    std::string primary_stat, secondary_stat;
    double primary_coef, secondary_coef;
};

static const std::vector<MapleJobDef> MAPLE_JOBS = {
    {"beginner",     "初心者",   "",       0, "str","dex", 3.2, 1.0},
    {"warrior",      "劍士",     "",       1, "str","dex", 4.8, 1.0},
    {"mage",         "法師",     "",       1, "int","luk", 4.4, 1.0},
    {"thief",        "盜賊",     "",       1, "luk","dex", 3.6, 1.0},
    {"archer",       "弓箭手",   "",       1, "dex","str", 4.2, 1.0},
    {"berserker",    "狂戰士",   "warrior",2, "str","dex", 4.8, 1.0},
    {"page",         "見習騎士", "warrior",2, "str","dex", 4.8, 1.0},
    {"icelightning", "冰雷",     "mage",   2, "int","luk", 4.4, 1.0},
    {"priest",       "僧侶",     "mage",   2, "int","luk", 4.4, 1.0},
    {"assassin",     "刺客",     "thief",  2, "luk","dex", 3.6, 1.0},
    {"bandit",       "俠盜",     "thief",  2, "luk","dex", 3.6, 1.0},
    {"hunter",       "獵人",     "archer", 2, "dex","str", 4.2, 1.0},
    {"crossbowman",  "弩弓手",   "archer", 2, "dex","str", 4.2, 1.0},
    // 三轉（70等解鎖，parent 指向對應的二轉職業）；主副屬性係數沿用二轉，職業平衡一樣走技能係數
    {"crusader",     "十字軍",     "berserker",    3, "str","dex", 4.8, 1.0},
    {"knight",       "騎士",       "page",         3, "str","dex", 4.8, 1.0},
    {"il_wizard",    "冰雷魔導士", "icelightning", 3, "int","luk", 4.4, 1.0},
    {"bishop",       "祭司",       "priest",       3, "int","luk", 4.4, 1.0},
    {"dart_kid",     "暗殺者",     "assassin",     3, "luk","dex", 3.6, 1.0},
    {"dagger_kid",   "神偷",       "bandit",       3, "luk","dex", 3.6, 1.0},
    {"ranger",       "遊俠",       "hunter",       3, "dex","str", 4.2, 1.0},
    {"xbow_ranger",  "狙擊手",     "crossbowman",  3, "dex","str", 4.2, 1.0},
};

static const MapleJobDef* maple_find_job(const std::string& key) {
    for (auto& j : MAPLE_JOBS) if (j.key == key) return &j;
    return nullptr;
}

static const MapleJobDef& maple_job_of(const MapleCharacter& c) {
    const MapleJobDef* j = maple_find_job(c.job);
    return j ? *j : *maple_find_job("beginner");
}

static std::vector<const MapleJobDef*> maple_first_jobs() {
    std::vector<const MapleJobDef*> out;
    for (auto& j : MAPLE_JOBS) if (j.tier == 1) out.push_back(&j);
    return out;
}
static std::vector<const MapleJobDef*> maple_second_jobs(const std::string& first_job_key) {
    std::vector<const MapleJobDef*> out;
    for (auto& j : MAPLE_JOBS) if (j.tier == 2 && j.parent == first_job_key) out.push_back(&j);
    return out;
}

static bool maple_can_first_job(const MapleCharacter& c) {
    return c.level >= 10 && c.job == "beginner";
}
static bool maple_can_second_job(const MapleCharacter& c) {
    return c.level >= 30 && maple_job_of(c).tier == 1;
}
// 三轉70等、四轉120等（四轉職業目前還沒設計，先留等級門檻常數）
static const int MAPLE_TIER3_JOB_LEVEL = 70;
static const int MAPLE_TIER4_JOB_LEVEL = 120;
static std::vector<const MapleJobDef*> maple_third_jobs(const std::string& second_job_key) {
    std::vector<const MapleJobDef*> out;
    for (auto& j : MAPLE_JOBS) if (j.tier == 3 && j.parent == second_job_key) out.push_back(&j);
    return out;
}
static bool maple_can_third_job(const MapleCharacter& c) {
    return c.level >= MAPLE_TIER3_JOB_LEVEL && maple_job_of(c).tier == 2;
}
static bool maple_can_fourth_job(const MapleCharacter& c) {
    return c.level >= MAPLE_TIER4_JOB_LEVEL && maple_job_of(c).tier == 3;
}
// 四轉任務第二階段：各三轉職業要上交的媒介（神偷有兩種可選，會導致不同的轉職結果）
static std::vector<std::string> maple_job4_mediums(const std::string& job) {
    if (job == "xbow_ranger") return {"etc_fire_capsule"};
    if (job == "ranger")      return {"etc_frost_capsule"};
    if (job == "il_wizard")   return {"etc_poison_shroom"};
    if (job == "dart_kid")    return {"etc_rusty_star"};
    if (job == "crusader")    return {"etc_nameless_sword"};
    if (job == "knight")      return {"etc_holy_whip"};
    if (job == "dagger_kid")  return {"etc_poison_shroom", "etc_nameless_sword"};
    if (job == "bishop")      return {"etc_holy_whip"};
    return {};
}

// 四轉完成敘述：依三轉職業（神偷依上交的媒介再分支）決定「XX之力」跟轉職後的職業名
static std::pair<std::string,std::string> maple_job4_result(const std::string& job, const std::string& medium) {
    if (job == "xbow_ranger") return {"火炎", "烈炎獵手"};
    if (job == "ranger")      return {"冰寒", "寒冰射手"};
    if (job == "il_wizard")   return {"毒素", "元素魔導士"};
    if (job == "dart_kid")    return {"極意", "夜使者"};
    if (job == "crusader")    return {"劍心", "英雄"};
    if (job == "knight")      return {"聖劍", "聖騎士"};
    if (job == "bishop")      return {"聖光", "主教"};
    if (job == "dagger_kid")  return (medium == "etc_nameless_sword") ? std::make_pair(std::string("極意"), std::string("暗夜行者"))
                                                                        : std::make_pair(std::string("毒素"), std::string("蝮蛇"));
    return {"神秘", "???"};
}

// ─── 技能 ───────────────────────────────────────────────────────────────────
// 每升一級給1點技能點。初心者3個技能各上限3點（剛好9點點滿）；
// 一轉起每個職業2個技能各上限10點。

struct MapleSkillDef {
    std::string key, name, desc, job;
    int max_level;
    std::string type; // "damage_fixed"（固定傷害）/"damage_coef"（技能係數%）/"buff_pct"（效果%）/"unlock"（滿級解鎖功能）
    std::vector<double> values; // 每級數值，index 0 = 1級
    std::string unlock_feature; // type=="unlock" 專用："equip" 或 "ap"
    std::vector<std::string> weapon_req; // 攻擊技能：需裝備的武器類型（任一即可）；空＝無限制
    int hits = 1;               // 攻擊技能一次動作打幾下（傷害 ×hits）
};

static const std::vector<MapleSkillDef> MAPLE_SKILLS = {
    // 初心者
    {"baby_throw", "嫩寶投擲術", "將傷害固定為所示數值", "beginner", 3, "damage_fixed", {10,20,30}, "", {}},
    {"free_equip", "換裝自由",   "點滿三點後開放裝備系統", "beginner", 3, "unlock", {}, "equip", {}},
    {"free_ap",    "能力值自由", "點滿三點後開放能力值系統", "beginner", 3, "unlock", {}, "ap", {}},
    // 盜賊
    {"double_throw", "雙飛閃", "快速投擲兩枚飛鏢攻擊敵人（每下套用技能係數，共 2 下）", "thief", 10, "damage_coef",
        {100,108,116,124,130,135,140,144,148,150}, "", {"拳套"}, 2},
    {"haste", "速度激發", "自己與周圍玩家的攻擊間隔縮短", "thief", 10, "buff_pct",
        {3,6,9,12,15,18,21,24,27,30}, "", {}},
    // 法師
    {"magic_claw", "魔力爪", "運用自身魔力化成尖銳的爪擊攻擊敵人", "mage", 10, "damage_coef",
        {120,140,160,175,180,190,200,210,220,230}, "", {"法杖"}},
    {"teleport", "瞬間移動", "自己的攻擊間隔縮短", "mage", 10, "buff_pct",
        {5,10,15,20,25,30,35,40,45,50}, "", {}},
    {"rage_slash", "魔天一擊", "粗暴地揮舞大劍攻擊敵人", "warrior", 10, "damage_coef",
        {170,190,210,230,250,270,290,310,330,350}, "", {"大劍"}},
    {"endurance", "自身強化", "冒險時擊殺後的休息時間縮短", "warrior", 10, "buff_pct",
        {2,4,6,8,10,12,14,16,18,20}, "", {}},
    // 弓箭手
    {"double_shot", "斷魂箭", "發射特製的箭矢射擊敵人", "archer", 10, "damage_coef",
        {196,202,208,214,220,226,234,240,250,260}, "", {"弓", "弩"}},
    {"eagle_eye", "霸王箭", "提升爆擊率", "archer", 10, "buff_pct",
        {4,8,12,16,20,24,28,32,36,40}, "", {}},

    // ── 二轉：武器精通／領悟／快速武器（每種武器一套，8 種武器 × 3 技能）─────
    // 大劍（狂戰士／見習騎士共用，掛在父職業 warrior 上）
    {"wm_gsword", "大劍精通", "熟練掌握大劍的揮舞訣竅，攻擊力下限隨等級提升（每級 +5% 武器熟練度）", "warrior", 10, "buff_pct",
        {5,10,15,20,25,30,35,40,45,50}, "", {}},
    {"we_gsword", "大劍領悟", "領悟大劍蘊含的奧義", "warrior", 10, "buff_pct",
        {2,4,6,8,10,12,14,16,18,20}, "", {}},
    {"wq_gsword", "快速大劍", "反覆鍛鍊揮劍節奏，點滿五級時永久提升大劍一階攻速", "warrior", 5, "buff_pct",
        {20,40,60,80,100}, "", {}},
    // 法杖（冰雷／僧侶共用，掛在父職業 mage 上）
    {"wm_staff", "法杖精通", "熟練掌握法杖的施法訣竅，攻擊力下限隨等級提升（每級 +5% 武器熟練度）", "mage", 10, "buff_pct",
        {5,10,15,20,25,30,35,40,45,50}, "", {}},
    {"we_staff", "法杖領悟", "領悟法杖蘊含的奧義", "mage", 10, "buff_pct",
        {2,4,6,8,10,12,14,16,18,20}, "", {}},
    {"wq_staff", "快速法杖", "反覆鍛鍊施法節奏，點滿五級時永久提升法杖一階攻速", "mage", 5, "buff_pct",
        {20,40,60,80,100}, "", {}},
    // 拳套（刺客）
    {"wm_claw", "拳套精通", "熟練掌握拳套的出拳訣竅，攻擊力下限隨等級提升（每級 +5% 武器熟練度）", "assassin", 10, "buff_pct",
        {5,10,15,20,25,30,35,40,45,50}, "", {}},
    {"we_claw", "拳套領悟", "領悟拳套蘊含的奧義", "assassin", 10, "buff_pct",
        {2,4,6,8,10,12,14,16,18,20}, "", {}},
    {"wq_claw", "快速拳套", "反覆鍛鍊出拳節奏，點滿五級時永久提升拳套一階攻速", "assassin", 5, "buff_pct",
        {20,40,60,80,100}, "", {}},
    // 匕首（俠盜）
    {"wm_dagger", "匕首精通", "熟練掌握匕首的揮舞訣竅，攻擊力下限隨等級提升（每級 +5% 武器熟練度）", "bandit", 10, "buff_pct",
        {5,10,15,20,25,30,35,40,45,50}, "", {}},
    {"we_dagger", "匕首領悟", "領悟匕首蘊含的奧義", "bandit", 10, "buff_pct",
        {2,4,6,8,10,12,14,16,18,20}, "", {}},
    {"wq_dagger", "快速匕首", "反覆鍛鍊揮舞節奏，點滿五級時永久提升匕首一階攻速", "bandit", 5, "buff_pct",
        {20,40,60,80,100}, "", {}},
    // 弓（獵人）
    {"wm_bow", "弓精通", "熟練掌握弓的拉弦訣竅，攻擊力下限隨等級提升（每級 +5% 武器熟練度）", "hunter", 10, "buff_pct",
        {5,10,15,20,25,30,35,40,45,50}, "", {}},
    {"we_bow", "弓領悟", "領悟弓術蘊含的奧義", "hunter", 10, "buff_pct",
        {2,4,6,8,10,12,14,16,18,20}, "", {}},
    {"wq_bow", "快速弓", "反覆鍛鍊拉弦節奏，點滿五級時永久提升弓兩階攻速", "hunter", 5, "buff_pct",
        {20,40,60,80,100}, "", {}},
    // 弩（弩弓手）
    {"wm_xbow", "弩精通", "熟練掌握弩的上弦訣竅，攻擊力下限隨等級提升（每級 +5% 武器熟練度）", "crossbowman", 10, "buff_pct",
        {5,10,15,20,25,30,35,40,45,50}, "", {}},
    {"we_xbow", "弩領悟", "領悟弩術蘊含的奧義", "crossbowman", 10, "buff_pct",
        {2,4,6,8,10,12,14,16,18,20}, "", {}},
    {"wq_xbow", "快速弩", "反覆鍛鍊上弦節奏，點滿五級時永久提升弩一階攻速", "crossbowman", 5, "buff_pct",
        {20,40,60,80,100}, "", {}},

    // ── 二轉：職業專屬技能（每職業 15 點：1~5 一組、1~10 一組）───────────────
    {"frenzy_berserker", "狂躁", "陷入戰鬥的狂熱，攻擊會不定期附加一次額外攻擊（1級每9下觸發一次、5級每5下觸發一次，此處數值換算成平均加成%）",
        "berserker", 5, "buff_pct", {11.1,12.5,14.3,16.7,20.0}, "", {}},
    {"strong_berserker", "遇強則強", "在野外首領戰與突襲首領戰中，討伐所需的時間縮短（每級 -1%，滿級 -10%）", "berserker", 10, "buff_pct",
        {1,2,3,4,5,6,7,8,9,10}, "", {}},

    {"element_page", "屬性賦予", "初步掌握屬性的使用方式，根據點數增強自己的輸出能力（每級 +4%）", "page", 5, "buff_pct",
        {4,8,12,16,20}, "", {}},
    {"strong_page", "遇強則強", "在野外首領戰與突襲首領戰中，討伐所需的時間縮短（每級 -1%，滿級 -10%）", "page", 10, "buff_pct",
        {1,2,3,4,5,6,7,8,9,10}, "", {}},

    {"mana_boost_ice", "魔力強化", "熟練掌握魔力的運行法則，根據點數強化魔力流動", "icelightning", 10, "buff_pct",
        {2,4,6,8,10,12,14,16,18,20}, "", {}},
    {"mana_resist_ice", "魔法封印", "總能找到野外首領法力薄弱的弱點；同時封印一般怪物的抵抗力",
        "icelightning", 10, "buff_pct", {3,6,9,12,15,18,21,24,27,30}, "", {}},

    {"angel_blessing", "天使祝福", "首領突襲戰中，全隊一起獲得來自上蒼的注視", "priest", 5, "buff_pct",
        {1,2,3,4,5}, "", {}},
    {"group_heal", "群體恢復", "不需要使用生命藥水，因此瘋幣收益略為增加（每級 +1%）", "priest", 10, "buff_pct",
        {1,2,3,4,5,6,7,8,9,10}, "", {}},

    {"curse_assassin", "詛咒術", "首領突襲戰中，全隊一起增加對首領的傷害", "assassin", 5, "buff_pct",
        {1,2,3,4,5}, "", {}},
    {"power_throw", "強力投擲", "開始掌握暗器的投擲技巧，提升爆擊率（每級 +5%）", "assassin", 10, "buff_pct",
        {5,10,15,20,25,30,35,40,45,50}, "", {}},

    {"curse_bandit", "詛咒術", "首領突襲戰中，全隊一起增加對首領的傷害", "bandit", 5, "buff_pct",
        {1,2,3,4,5}, "", {}},
    {"spin_slash", "迴旋斬", "用匕首對敵人進行快速斬擊", "bandit", 10, "damage_coef",
        {20,27,33,40,47,53,60,67,73,80}, "", {"匕首"}, 4},

    {"dragon_arrow_hunter", "龍魂箭", "對發射的箭矢灌注龍之力，增加總傷害（每級 +1%）", "hunter", 5, "buff_pct",
        {1,2,3,4,5}, "", {}},
    {"invisible_bow", "無形之弓", "對弓的掌握越發熟練，減少擊殺後休息時間（每級 -2%）", "hunter", 10, "buff_pct",
        {2,4,6,8,10,12,14,16,18,20}, "", {}},

    {"dragon_arrow_xbow", "龍魂箭", "對發射的箭矢灌注龍之力，增加總傷害（每級 +1%）", "crossbowman", 5, "buff_pct",
        {1,2,3,4,5}, "", {}},
    {"invisible_xbow", "無形之弩", "對弩的掌握越發熟練，減少擊殺後休息時間（每級 -2%）", "crossbowman", 10, "buff_pct",
        {2,4,6,8,10,12,14,16,18,20}, "", {}},

    // ── 三轉：70等解鎖，每個職業3~4個技能，效果都已接進戰鬥／冒險公式。
    // 單下攻擊技能，滿級提高到460%；前期每級加比較多、後期趨緩（遞減式成長，頭尾不變）
    {"crusader_dark_blade", "黑暗劍", "揮舞蘊含黑暗力量的大劍攻擊敵人", "crusader", 20, "damage_coef",
        {270,289,307,324,340,355,369,382,394,405,415,424,432,439,445,450,454,457,459,460}, "", {"大劍"}},
    {"crusader_encourage", "激勵", "鼓舞全隊士氣，增加首領傷害並提升攻擊力", "crusader", 20, "buff_pct",
        {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20}, "", {}},
    {"crusader_focus", "鬥氣集中", "凝聚鬥氣提升自身攻擊力", "crusader", 15, "buff_pct",
        {2,4,6,8,10,12,14,16,18,20,22,24,26,28,30}, "", {}},

    // 單下攻擊技能，滿級提高到430%；前期每級加比較多、後期趨緩（遞減式成長，頭尾不變）
    {"knight_element_strike", "屬性攻擊", "將元素力量注入大劍揮擊敵人", "knight", 20, "damage_coef",
        {240,259,277,294,310,325,339,352,364,375,385,394,402,409,415,420,424,427,429,430}, "", {"大劍"}},
    {"knight_magic_break", "魔防消除", "削弱敵人的魔法防禦力，增加總傷害（每級 +1%）；首領突襲戰中，額外增加自己與隊伍裡法師系（冰雷/僧侶/冰雷魔導士/祭司）隊友的首領傷害（每級 +1%）", "knight", 20, "buff_pct",
        {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20}, "", {}},
    {"knight_enchant_fire", "火屬性附魔", "為武器附加火之力", "knight", 10, "buff_pct",
        {1,2,3,4,5,6,7,8,9,10}, "", {}},
    {"knight_enchant_ice", "冰屬性附魔", "為武器附加冰之力", "knight", 10, "buff_pct",
        {1,2,3,4,5,6,7,8,9,10}, "", {}},
    {"knight_enchant_lightning", "雷屬性附魔", "為武器附加雷之力", "knight", 10, "buff_pct",
        {1,2,3,4,5,6,7,8,9,10}, "", {}},

    // 本身只打1下；電閃雷鳴滿級後才會變成2下（只認冰雷合擊，魔力爪沒有這個加成）。
    // 13級170%起，電閃雷鳴點滿後2下合計340%就贏過魔力爪(230%+100%=330%)；滿20級2下合計360%；前期每級加比較多、後期趨緩（頭尾不變）
    {"il_wizard_combo", "冰雷合擊", "連續施放冰與雷的合擊魔法攻擊敵人（屬冰）；電閃雷鳴滿級後可以額外多打一下", "il_wizard", 20, "damage_coef",
        {75,86,96,106,115,124,132,140,147,154,160,166,170,172,174,176,177,178,179,180}, "", {"法杖"}, 1},
    // 沿用舊有的「續能激發」死代碼鉤子：每級攻擊力+1、攻擊間隔-0.5秒、冒險休息時間-1秒（三個效果同時生效）
    {"energy_boost", "蓄能強化", "蓄積魔力強化自身", "il_wizard", 20, "buff_pct",
        {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20}, "", {}},
    {"il_wizard_thunder", "電閃雷鳴", "召喚雷電助攻，滿5級後，使用「冰雷合擊」時額外多打一下（魔力爪沒有這個加成）", "il_wizard", 5, "buff_pct",
        {1,2,3,4,5}, "", {}},

    // 僧侶整體輸出偏高，係數原本砍到冒險DPM墊底（滿級220%），後來整體 +30% 補強到滿級250%
    // 前期每級加比較多、後期趨緩（頭尾不變），Lv14 就能超過法師魔力爪的230%（不用點滿才贏）
    {"bishop_holy_light", "聖光", "召喚聖光轟擊敵人（屬聖）", "bishop", 20, "damage_coef",
        {60,75,90,105,120,135,150,165,180,195,210,218,225,232,236,240,243,246,248,250}, "", {"法杖"}},
    {"bishop_prayer", "祈禱", "首領突襲戰中，向上蒼祈禱讓全隊一起增加對首領的傷害（隊伍取最高等級，每級 +1%）；自身冒險經驗獲得量隨等級慢慢增加，滿級時額外 ×1.5", "bishop", 20, "buff_pct",
        {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20}, "", {}},
    {"bishop_reflect", "魔法反射", "將反射的力量轉化為己用，提升總傷害倍率（每級 +2%）", "bishop", 10, "buff_pct",
        {2,4,6,8,10,12,14,16,18,20}, "", {}},

    {"dart_kid_clone", "影分身", "分裂出分身協助攻擊，提升總傷害（每級 +2.5%，滿20級 +50%）", "dart_kid", 20, "buff_pct",
        {2.5,5,7.5,10,12.5,15,17.5,20,22.5,25,27.5,30,32.5,35,37.5,40,42.5,45,47.5,50}, "", {}},
    {"dart_kid_doublejump", "二段跳", "身輕如燕，增加冒險的經驗獲得量（每級 +2%）", "dart_kid", 10, "buff_pct",
        {2,4,6,8,10,12,14,16,18,20}, "", {}},
    {"dart_kid_potion", "藥劑精通", "更有效率地使用藥劑，冒險時擊殺後的休息時間縮短、瘋幣收益增加（每級 -1% 休息時間、+1% 瘋幣）", "dart_kid", 10, "buff_pct",
        {1,2,3,4,5,6,7,8,9,10}, "", {}},
    {"dart_kid_luck", "幸運術", "施展幸運咒術，增加冒險的瘋幣收益（每級 +2%）", "dart_kid", 10, "buff_pct",
        {2,4,6,8,10,12,14,16,18,20}, "", {}},

    // 滿級4下合計提高到360%；前期每級加比較多、後期趨緩（頭尾不變）
    {"dagger_kid_leaf", "落葉斬", "如落葉般連續揮動匕首斬擊敵人", "dagger_kid", 20, "damage_coef",
        {52,56,60,63,66,69,72,74,76,78,80,82,83,84,85,86,87,88,89,90}, "", {"匕首"}, 4},
    {"dagger_kid_coinbomb", "瘋幣護盾", "提高瘋幣的使用效率，降低消耗量（每級 +1%）", "dagger_kid", 20, "buff_pct",
        {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20}, "", {}},
    {"dagger_kid_coinshield", "瘋幣炸彈", "使用瘋幣造成攻擊獲得額外經驗值：冒險瘋幣收益直接-30%；經驗獲得量則隨等級慢慢增加（每級+2%，滿級+20%）", "dagger_kid", 10, "buff_pct",
        {2,4,6,8,10,12,14,16,18,20}, "", {}},

    // 滿級提高到140%，2下合計280%，比斷魂箭(單下260%)高多了；前期每級加比較多、後期趨緩（頭尾不變）
    // 2下合計 Lv14 就有266% 超過斷魂箭的260%，不用點滿才贏
    {"ranger_gemini", "雙子星攻擊", "召喚雙生星辰之力射擊敵人", "ranger", 20, "damage_coef",
        {40,48,56,64,72,80,88,96,104,112,120,126,130,133,135,136,137,138,139,140}, "", {"弓"}, 2},
    {"octopus_turret", "章魚炮台", "召喚章魚炮台協助攻擊，提升裝備攻擊力",
        "ranger", 20, "buff_pct", {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20}, "", {}},
    {"ranger_gale_step", "疾風步", "如疾風般的步法，縮短自己的攻擊間隔（每級 -0.1 秒）", "ranger", 10, "buff_pct",
        {2,4,6,8,10,12,14,16,18,20}, "", {}},

    // 前期每級加比較多、後期趨緩（頭尾不變）
    {"xbow_ranger_aimed", "定向攻擊", "瞄準要害射擊敵人", "xbow_ranger", 20, "damage_coef",
        {147,172,196,219,240,260,279,296,312,327,340,352,363,372,380,387,392,396,399,400}, "", {"弩"}},
    {"xbow_ranger_scope", "狙擊鏡強化", "強化瞄準鏡的精準度，提升爆擊率（每級 +1%）", "xbow_ranger", 20, "buff_pct",
        {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20}, "", {}},
    {"xbow_ranger_retreat", "戰場脫離", "戰鬥中隨時脫離戰場，冒險時擊殺後的休息時間縮短（每級 -4%）", "xbow_ranger", 10, "buff_pct",
        {4,8,12,16,20,24,28,32,36,40}, "", {}},

    // 四轉：所有四轉職業共用（不分職業），完成四轉任務後解鎖。只加成「自己分配的能力值」部分，不含裝備等外部加成
    {"god_blessing", "女神祝福", "女神的祝福由內而外增強了你的四維",
        "job4", 20, "buff_pct", {0.5,1,1.5,2,2.5,3,3.5,4,4.5,5,5.5,6,6.5,7,7.5,8,8.5,9,9.5,10}, "", {}},

    // 四轉：狙擊手(xbow_ranger) → 烈炎獵手 專屬技能
    {"xbow_ranger4_speed", "最終極速",
        "快！快！快！我不想看到任何同伴出事！",
        "xbow_ranger4", 5, "buff_pct", {1,2,3,4,5}, "", {}}, // values僅供顯示級數，實際效果查表另算（見 maple_final_velocity_* 系列函式）
    {"xbow_ranger4_rest", "戰場脫離+",
        "轉身不看爆炸，才是藝術。",
        "xbow_ranger4", 10, "buff_pct", {10,20,30,40,50,60,70,80,90,100}, "", {}},
    {"xbow_ranger4_crit", "會心之眼",
        "長年的戰場經驗使你可以更容易看到敵人的弱點...",
        "xbow_ranger4", 10, "buff_pct", {1,2,3,4,5,6,7,8,9,10}, "", {}},
    {"xbow_ranger4_snipe", "烈炎神狙",
        "用最短的時間，打最多的傷害，我、即是、光。召喚烈炎灌注弩箭貫穿敵人", "xbow_ranger4", 10,
        "damage_coef", {470,486,500,513,525,535,543,550,556,560}, "", {"弩"}},

    // 四轉：遊俠(ranger) → 寒冰射手 專屬技能
    {"ranger4_deathmark", "閃。索命",
        "索命咒？",
        "ranger4", 5, "buff_pct", {20,40,60,80,100}, "", {}},
    {"ranger4_reload", "換彈加速",
        "只要少一顆子彈，我就要換一次彈夾。",
        "ranger4", 10, "buff_pct", {10,20,30,40,50,60,70,80,90,100}, "", {}},
    {"ranger4_crit", "會心之眼",
        "長年的戰場經驗使你可以更容易看到敵人的弱點...",
        "ranger4", 10, "buff_pct", {1,2,3,4,5,6,7,8,9,10}, "", {}},
    {"ranger4_snipe", "冰霜射擊",
        "畢竟我是寒冰射手嘛。連射三箭貫穿冰霜之力", "ranger4", 10,
        "damage_coef", {86,89,93,96,98,100,102,103,104,105}, "", {"弓"}, 3},

    // 四轉：十字軍(crusader) → 英雄 專屬技能
    {"crusader4_dance", "無雙劍舞",
        "這版本真的無雙，看到誰就扁、看到誰就舞，看到怪我就是給他框框兩下。揮劍連砍敵人；"
        "身法固定鎖定在攻速階梯的最快階",
        "crusader4", 10, "damage_coef", {192,216,238,257,274,289,302,312,320,326}, "", {"大劍"}, 2},
    {"crusader4_burst", "鬥氣爆發",
        "榨乾自己的所有潛力，以攻擊速度為代價蓄能造成極大傷害量。蓄力一擊轟向敵人",
        "crusader4", 10, "damage_coef", {1050,1281,1491,1679,1845,1989,2112,2213,2292,2350}, "", {"大劍"}},
    {"crusader4_descent", "英雄降臨",
        "作為英雄，對首領的擊打能力大幅度增強",
        "crusader4", 10, "buff_pct", {2,4,6,8,10,12,14,16,18,20}, "", {}},

    // 四轉：騎士(knight) → 聖騎士 專屬技能
    {"knight4_holy_enchant", "聖光附魔",
        "熟練掌握聖光，可以附魔到武器上",
        "knight4", 10, "buff_pct", {2,4,6,8,10,12,14,16,18,20}, "", {}},
    {"knight4_shockwave", "騎士衝擊波",
        "騎士衝擊波！騎士衝擊波！騎士衝擊波！啪，沒了？對單體敵人揮出衝擊波",
        "knight4", 10, "damage_coef", {450,521,586,644,695,739,777,808,832,850}, "", {"大劍"}},
    {"knight4_divine_strike", "鬼神之擊",
        "召喚巨大聖錘對所有敵人造成巨量輸出，但出手速度緩慢。"
        "固定每300秒才能使用一次（不受任何攻速加成影響）；冒險時一次最多清3隻怪（一擊秒殺才算），"
        "首領突襲／野外首領只有單一目標，就只打這一下",
        "knight4", 10, "damage_coef", {900,1041,1170,1286,1388,1477,1553,1615,1664,1700}, "", {"大劍"}},
    {"knight4_shield_mastery", "盾防精通",
        "當中規中矩的聖騎士，也沒什麼不好。",
        "knight4", 5, "buff_pct", {10,20,30,40,50}, "", {}},

    // 四轉：冰雷魔導士(il_wizard) → 元素魔導士 專屬技能
    {"il_wizard4_resist_hell", "抗擊地獄",
        "奪走首領／野王的抗性，使其對冰／雷／火／聖屬性都更加弱勢。",
        "il_wizard4", 5, "buff_pct", {1,2,3,4,5}, "", {}},
    {"il_wizard4_firestorm", "火焰風暴",
        "第一個掌握的火屬性魔法，還不太掌握與自身屬性相悖的魔法，因此只能夠使用大範圍AOE。"
        "召喚熾焰席捲敵人（屬火），對敵人造成無視防禦力的傷害",
        "il_wizard4", 10, "damage_coef", {530,578,622,661,695,725,751,772,788,800}, "", {"法杖"}},
    {"il_wizard4_lightning_needle", "雷針",
        "可以精準如針灸般對敵人進行刺擊，是自身魔力掌握的證明，必定爆擊。"
        "召喚雷針貫穿敵人（屬雷）；等級夠高時會多打一下",
        "il_wizard4", 10, "damage_coef", {78,91,103,113,122,130,137,143,147,150}, "", {"法杖"}, 2},
    {"il_wizard4_freeze", "凝冰結凍",
        "作為陪伴你一生的原生冰屬性，熟練掌握的特性，使得你原本的技能威力更加強大。",
        "il_wizard4", 10, "buff_pct", {10,20,30,40,50,60,70,80,90,100}, "", {}},

    // 四轉：祭司(bishop) → 主教 專屬技能
    {"bishop4_wrath", "天怒",
        "神的發言人，不會留下慈悲。",
        "bishop4", 20, "damage_coef", {12,15,18,21,24,27,30,32,34,36,38,40,42,44,45,46,47,48,49,50}, "", {"法杖"}},
    {"bishop4_purify", "感化蒼生",
        "教會招人喔<3。",
        "bishop4", 1, "unlock", {1}, "", {}},
    {"bishop4_revive", "復甦之光",
        "命不該絕，地獄不收。",
        "bishop4", 1, "unlock", {1}, "", {}},
    {"bishop4_shield", "聖盾護鎧",
        "上套、上盾、免CC！",
        "bishop4", 3, "unlock", {1,2,3}, "", {}},
    {"bishop4_grace", "聖靈祈禱",
        "領域展開。",
        "bishop4", 10, "buff_pct", {0.00025,0.0005,0.00075,0.001,0.00125,0.0015,0.00175,0.002,0.00225,0.0025}, "", {}},

    // 四轉：暗殺者(dart_kid) → 夜使者 專屬技能
    {"dart_kid4_triple", "三飛閃",
        "尊貴的夜使者大人最寶貴的技能。快速投擲三枚飛鏢攻擊敵人",
        "dart_kid4", 15, "damage_coef", {104,116,127,138,148,157,165,173,180,186,192,197,201,205,208}, "", {"拳套"}, 3},
    {"dart_kid4_taunt", "挑釁",
        "你多屌。",
        "dart_kid4", 10, "buff_pct", {1.03,1.06,1.09,1.12,1.15,1.18,1.21,1.24,1.27,1.30}, "", {}},
    {"dart_kid4_poison", "飛毒殺",
        "從用毒天才那裡偷取到的技藝，造成毒屬性傷害。",
        "dart_kid4", 5, "buff_pct", {6,12,18,24,30}, "", {}},
    {"dart_kid4_invis", "無形標",
        "目標看不到你的攻擊武器，使你更容易命中弱點。",
        "dart_kid4", 5, "buff_pct", {2,4,6,8,10}, "", {}},

    // 四轉：神偷(dagger_kid，選毒之菇媒介) → 蝮蛇 專屬技能
    {"dagger_kid4_fatal", "致命暗殺",
        "將毒的技藝與自身經歷結合的連續組合技，將重心放在毒素的嵌入上。快速對敵人造成四下傷害",
        "dagger_kid4_poison", 10, "damage_coef", {74,78,82,85,88,90,92,94,95,96}, "", {"匕首"}, 4},
    {"dagger_kid4_toxin", "淬毒",
        "蝮蛇的基本功，造成致命威脅。",
        "dagger_kid4_poison", 10, "buff_pct", {1,2,3,4,5,6,7,8,9,10}, "", {}},
    {"dagger_kid4_poisonplus", "飛毒殺+",
        "自身感悟研發的技能，造成額外毒屬性傷害。",
        "dagger_kid4_poison", 10, "buff_pct", {12,24,36,48,60,72,84,96,108,120}, "", {}},
    {"dagger_kid4_rain", "毒雨",
        "將手中特製的毒瓶丟出至空中後投擲小刀擊破，使敵人全部淋到你的特製毒藥。",
        "dagger_kid4_poison", 5, "buff_pct", {1.02,1.04,1.06,1.08,1.10}, "", {}},

    // 四轉：神偷(dagger_kid，選無名劍媒介) → 暗夜行者 專屬技能
    {"dagger_kid4_sword_poison", "飛毒殺",
        "從用毒天才那裡偷取到的技藝，造成毒屬性傷害。",
        "dagger_kid4_sword", 5, "buff_pct", {6,12,18,24,30}, "", {}},
    {"dagger_kid4_sword_fatal", "致命暗殺",
        "一心一意以奪走敵人生命為目標領悟的技能，彷彿揮出的每一刀都是生命的最後一刀。快速對敵人造成四下傷害",
        "dagger_kid4_sword", 10, "damage_coef", {74,78,82,85,88,90,92,94,95,96}, "", {"匕首"}, 4},
    {"dagger_kid4_sword_followup", "補刀",
        "專業的殺手，不會放跑任何一具屍體。在「致命暗殺」結束後，額外造成一擊不吃爆擊傷害的痛擊",
        "dagger_kid4_sword", 10, "buff_pct", {110,120,130,140,150,160,170,180,190,200}, "", {}},
    {"dagger_kid4_sword_taunt", "挑釁",
        "你多屌。",
        "dagger_kid4_sword", 10, "buff_pct", {1.03,1.06,1.09,1.12,1.15,1.18,1.21,1.24,1.27,1.30}, "", {}},
};

static const MapleSkillDef* maple_find_skill(const std::string& key) {
    for (auto& s : MAPLE_SKILLS) if (s.key == key) return &s;
    return nullptr;
}
static std::vector<const MapleSkillDef*> maple_skills_for_job(const std::string& job_key) {
    std::vector<const MapleSkillDef*> out;
    for (auto& s : MAPLE_SKILLS) if (s.job == job_key) out.push_back(&s);
    return out;
}
static int maple_skill_level(const MapleCharacter& c, const std::string& key) {
    auto it = c.skill_levels.find(key);
    return it != c.skill_levels.end() ? it->second : 0;
}
static bool maple_skill_maxed(const MapleCharacter& c, const std::string& key) {
    const MapleSkillDef* sd = maple_find_skill(key);
    return sd && maple_skill_level(c, key) >= sd->max_level;
}
// 取某 buff 技能目前等級的數值（未學會回 0）
static double maple_buff_value(const MapleCharacter& c, const std::string& key) {
    const MapleSkillDef* sd = maple_find_skill(key);
    if (!sd) return 0.0;
    int lvl = maple_skill_level(c, key);
    if (lvl <= 0 || lvl > (int)sd->values.size()) return 0.0;
    return sd->values[lvl - 1];
}
static bool maple_equip_unlocked(const MapleCharacter& c) { return maple_skill_maxed(c, "free_equip"); }
static bool maple_ap_unlocked(const MapleCharacter& c)    { return maple_skill_maxed(c, "free_ap"); }

static int maple_sp_total(const MapleCharacter& c) { return c.level - 1 + c.bonus_sp; }
static int maple_sp_spent(const MapleCharacter& c) {
    int total = 0;
    for (auto& [k, v] : c.skill_levels) total += v;
    return total;
}
static int maple_sp_unspent(const MapleCharacter& c) { return maple_sp_total(c) - maple_sp_spent(c); }

// 四轉：三轉職業(含角色) → 該職業專屬四轉技能組的job key（還沒設計的職業回傳空字串，只會看到通用的「job4」那組）
// 神偷(dagger_kid)比較特別：同一個三轉職業依四轉媒介(job4_medium)分成兩個不同的四轉技能組
static std::string maple_job4_class_key(const MapleCharacter& c) {
    const std::string& job3 = c.job;
    if (job3 == "xbow_ranger") return "xbow_ranger4";
    if (job3 == "ranger")      return "ranger4";
    if (job3 == "crusader")    return "crusader4";
    if (job3 == "knight")      return "knight4";
    if (job3 == "il_wizard")   return "il_wizard4";
    if (job3 == "bishop")      return "bishop4";
    if (job3 == "dart_kid")    return "dart_kid4";
    if (job3 == "dagger_kid")  return (c.job4_medium == "etc_nameless_sword") ? "dagger_kid4_sword" : "dagger_kid4_poison";
    return "";
}
// 四轉技能組的顯示名稱（給技能頁分組標題、下拉選單用）
static std::string maple_job4_class_name(const std::string& key) {
    if (key == "xbow_ranger4") return "烈炎獵手";
    if (key == "ranger4")      return "寒冰射手";
    if (key == "crusader4")    return "英雄";
    if (key == "knight4")      return "聖騎士";
    if (key == "il_wizard4")   return "元素魔導士";
    if (key == "bishop4")      return "主教";
    if (key == "dart_kid4")    return "夜使者";
    if (key == "dagger_kid4_poison") return "蝮蛇";
    if (key == "dagger_kid4_sword")  return "暗夜行者";
    return key;
}
// 角色顯示用的職業名稱：完成四轉（job4_stage>=4）顯示四轉職業名，否則顯示目前職業
static std::string maple_job_display_name(const MapleCharacter& c) {
    if (c.job4_stage >= 4) {
        std::string k = maple_job4_class_key(c);
        if (!k.empty()) return maple_job4_class_name(k);
    }
    return maple_job_of(c).name;
}

// 轉職後仍要看得到之前職業的技能：一律顯示初心者技能，加上目前一轉父職業的技能（武器共用的技能掛在父職業上），
// 二轉後再加上該二轉職業自己專屬的技能，三轉後再加上該三轉職業自己專屬的技能
static std::vector<std::string> maple_visible_skill_jobs(const MapleCharacter& c) {
    std::vector<std::string> out = {"beginner"};
    const MapleJobDef& j = maple_job_of(c);
    if (j.tier == 1) out.push_back(j.key);
    else if (j.tier == 2) { out.push_back(j.parent); out.push_back(j.key); }
    else if (j.tier == 3) {
        out.push_back(j.key);
        const MapleJobDef* j2 = maple_find_job(j.parent);   // 二轉父職業
        if (j2) { out.push_back(j2->key); if (!j2->parent.empty()) out.push_back(j2->parent); }
    }
    if (c.job4_stage >= 4) {
        out.push_back("job4"); // 四轉：所有職業共用的「女神祝福」
        std::string k = maple_job4_class_key(c);
        if (!k.empty()) out.push_back(k); // 四轉：該職業專屬技能組
    }
    return out;
}
static bool maple_skill_visible(const MapleCharacter& c, const std::string& skill_job) {
    for (auto& vj : maple_visible_skill_jobs(c)) if (vj == skill_job) return true;
    return false;
}

// ─── 裝備欄位 ───────────────────────────────────────────────────────────────
// 顯示／更換順序固定：武器、副武器、耳環、戒指、項鍊、頭盔、手套、套服、鞋子

struct MapleSlotDef { std::string key, name, icon; };
static const std::vector<MapleSlotDef> MAPLE_SLOTS = {
    {"weapon",   "武器", "⚔️"},
    {"offhand",  "副武器", "🔰"},
    {"earring",  "耳環", "👂"},
    {"ring",     "戒指1", "💍"},
    {"ring2",    "戒指2", "💍"},
    {"necklace", "項鍊", "📿"},
    {"helmet",   "頭盔", "🪖"},
    {"glove",    "手套", "🧤"},
    {"clothes",  "套服", "👘"},
    {"shoes",    "鞋子", "👟"},
};

// 裝備欄位能裝哪一種 MapleItemDef::slot 的道具（兩格戒指都只收 slot=="ring"）
static std::string maple_slot_item_kind(const std::string& slot) {
    return slot == "ring2" ? std::string("ring") : slot;
}

// MapleItemDef／MAPLE_ITEMS／MAPLE_WEAPON_TYPES／MAPLE_ARMORS 等裝備資料定義都搬到 maple_items.h 了。

static std::string maple_atk_speed_name(int sec) {
    if (sec <= 30) return "最快";
    if (sec <= 45) return "較快";
    if (sec <= 60) return "普通";
    if (sec <= 70) return "較慢";
    return "最慢";
}

static const MapleItemDef* maple_find_item(const std::string& key) {
    if (key.empty()) return nullptr;
    for (auto& it : MAPLE_ITEMS) if (it.key == key) return &it;
    return nullptr;
}
static const MapleItemDef* maple_find_item_by_id(int id) {
    if (!id) return nullptr;
    for (auto& it : MAPLE_ITEMS) if (it.item_id == id) return &it;
    return nullptr;
}

// ─── 強化裝備實例 ─────────────────────────────────────────────────────────────
// eq_* 欄位存 "#<id>" 代表指向 enh_items 中的強化實例，否則是純裝備 key。
static bool maple_eq_is_enh(const std::string& s) { return s.size() > 1 && s[0] == '#'; }
static int  maple_eq_enh_id(const std::string& s) { return maple_eq_is_enh(s) ? atoi(s.c_str() + 1) : 0; }

static const MapleEnhItem* maple_find_enh(const MapleCharacter& c, int id) {
    if (id <= 0) return nullptr;
    for (auto& e : c.enh_items) if (e.id == id) return &e;
    return nullptr;
}
static MapleEnhItem* maple_find_enh(MapleCharacter& c, int id) {
    if (id <= 0) return nullptr;
    for (auto& e : c.enh_items) if (e.id == id) return &e;
    return nullptr;
}

// 某部位存的原始字串（可能是 "#id" 或裝備 key 或空）
static std::string maple_equipped_raw(const MapleCharacter& c, const std::string& slot) {
    if (slot == "weapon")   return c.eq_weapon;
    if (slot == "offhand")  return c.eq_offhand;
    if (slot == "earring")  return c.eq_earring;
    if (slot == "ring")     return c.eq_ring;
    if (slot == "ring2")    return c.eq_ring2;
    if (slot == "necklace") return c.eq_necklace;
    if (slot == "helmet")   return c.eq_helmet;
    if (slot == "glove")    return c.eq_glove;
    if (slot == "clothes")  return c.eq_clothes;
    if (slot == "shoes")    return c.eq_shoes;
    return "";
}
// 某部位目前裝備的「基礎裝備 key」（強化實例會解析回 base_key）
static std::string maple_equipped_key(const MapleCharacter& c, const std::string& slot) {
    std::string s = maple_equipped_raw(c, slot);
    if (maple_eq_is_enh(s)) {
        const MapleEnhItem* e = maple_find_enh(c, maple_eq_enh_id(s));
        return e ? e->base_key : std::string();
    }
    return s;
}
// 某部位目前裝備的強化實例（沒有則 nullptr）
static const MapleEnhItem* maple_equipped_enh(const MapleCharacter& c, const std::string& slot) {
    std::string s = maple_equipped_raw(c, slot);
    return maple_eq_is_enh(s) ? maple_find_enh(c, maple_eq_enh_id(s)) : nullptr;
}
// 此強化實例 id 是否正穿在身上（任一部位）
static bool maple_enh_is_equipped(const MapleCharacter& c, int id) {
    static const char* slots[] = {"weapon","offhand","earring","ring","ring2","necklace","helmet","glove","clothes","shoes"};
    for (auto* s : slots) if (maple_eq_enh_id(maple_equipped_raw(c, s)) == id) return true;
    return false;
}

// ─── 潛能：詞條種類定義（骰算邏輯在後面 maple_potential_reroll 附近，這裡先放顯示／早期公式會用到的查表函式）───
enum {
    POT_ATK_PCT = 0,      // 攻擊力+1~3%（稀有以上）
    POT_RANDSTAT_PCT,     // 隨機屬性+1~3%（稀有以上，力/敏/智/幸四選一）
    POT_BOSS_DMG,         // BOSS傷害+2~5%
    POT_ATK_FLAT,         // 攻擊力+2~5
    POT_RANDSTAT_FLAT,    // 隨機屬性+10/20/30/40（力/敏/智/幸四選一）
    POT_REST_SEC,         // 冒險休息時間-1/2/3/4秒
    POT_ATK_SPEED,        // 攻擊間隔-1/2秒（史詩以上）
    POT_COIN_PCT,         // 冒險瘋幣收益+2/3/4/5%
    POT_EXP_PCT,          // 冒險經驗收益+2/3/4/5%
    POT_TYPE_COUNT
};
struct MaplePotTypeDef { int min_grade; std::string name; };
static const MaplePotTypeDef MAPLE_POT_TYPES[POT_TYPE_COUNT] = {
    {1, "攻擊力"},        // POT_ATK_PCT（顯示另外處理百分比）
    {1, "隨機屬性"},      // POT_RANDSTAT_PCT
    {0, "BOSS傷害"},      // POT_BOSS_DMG
    {0, "攻擊力"},        // POT_ATK_FLAT
    {0, "隨機屬性"},      // POT_RANDSTAT_FLAT
    {0, "冒險休息時間"},  // POT_REST_SEC
    {2, "攻擊間隔"},      // POT_ATK_SPEED
    {0, "冒險瘋幣收益"},  // POT_COIN_PCT
    {0, "冒險經驗收益"},  // POT_EXP_PCT
};
static const char* MAPLE_POT_GRADE_NAME[4] = {"普通", "稀有", "史詩", "傳說"};
// 某詞條種類在這個強化實例三行潛能裡的加總（不分主副屬性；給 POT_RANDSTAT_* 以外的種類用）
static double maple_pot_line_value(const MapleEnhItem* e, int type) {
    if (!e) return 0.0;
    double total = 0;
    if (e->pot1_type == type) total += e->pot1_value;
    if (e->pot2_type == type) total += e->pot2_value;
    if (e->pot3_type == type) total += e->pot3_value;
    return total;
}
// 某詞條種類＋指定屬性（sub：0=力量/1=敏捷/2=智力/3=幸運）的加總；給 POT_RANDSTAT_* 用
static double maple_pot_stat_value(const MapleEnhItem* e, int type, int sub) {
    if (!e) return 0.0;
    double total = 0;
    if (e->pot1_type == type && e->pot1_sub == sub) total += e->pot1_value;
    if (e->pot2_type == type && e->pot2_sub == sub) total += e->pot2_value;
    if (e->pot3_type == type && e->pot3_sub == sub) total += e->pot3_value;
    return total;
}
// 角色身上「所有開放潛能的部位」（副武器＋頭盔）某詞條的加總：計算效果時一律用這兩個，不要只看副武器
// （頭盔洗不到攻擊力%/攻擊力/BOSS傷害/攻擊間隔，但用同一個加總函式也不會多算）
static double maple_pot_total(const MapleCharacter& c, int type) {
    return maple_pot_line_value(maple_equipped_enh(c, "offhand"), type)
         + maple_pot_line_value(maple_equipped_enh(c, "helmet"), type);
}
static double maple_pot_stat_total(const MapleCharacter& c, int type, int sub) {
    return maple_pot_stat_value(maple_equipped_enh(c, "offhand"), type, sub)
         + maple_pot_stat_value(maple_equipped_enh(c, "helmet"), type, sub);
}
// 潛能「隨機屬性」系列的 sub：0=力量/1=敏捷/2=智力/3=幸運（四選一，不分職業主副屬性）
static const char* MAPLE_POT_SUBSTAT_NAME[4] = {"力量", "敏捷", "智力", "幸運"};
static int maple_pot_sub_for_stat(const std::string& stat) {
    if (stat == "str") return 0;
    if (stat == "dex") return 1;
    if (stat == "int") return 2;
    return 3; // luk
}
// 某一行的顯示文字
static std::string maple_pot_line_text(int type, double value, int sub) {
    if (type < 0) return "（空）";
    const auto& td = MAPLE_POT_TYPES[type];
    std::string suffix;
    if (type == POT_RANDSTAT_PCT || type == POT_RANDSTAT_FLAT)
        suffix = std::string("（") + MAPLE_POT_SUBSTAT_NAME[sub >= 0 && sub < 4 ? sub : 0] + "）";
    bool is_pct = (type == POT_ATK_PCT || type == POT_RANDSTAT_PCT || type == POT_BOSS_DMG
                 || type == POT_COIN_PCT || type == POT_EXP_PCT);
    std::string val = is_pct ? ("+" + std::to_string((int)value) + "%") : ("+" + std::to_string((int)value));
    if (type == POT_REST_SEC || type == POT_ATK_SPEED) val = "-" + std::to_string((int)value) + "秒";
    return td.name + " " + val + suffix;
}

// ─── 售出（把汰換掉的裝備換回瘋幣）────────────────────────────────────────────
// 基礎售價：商店有賣的裝備＝售價的40%；商店沒賣（首領掉落的特殊裝備）給固定保底價。
// 能不能賣給遊戲換瘋幣（不能賣的仍可 !交易）：副武器、潛能方塊（避免象徵換方塊再賣變成刷瘋幣）
static bool maple_item_shop_sellable(const MapleItemDef& it) {
    return it.slot != "offhand" && it.key != "potential_cube" && it.key != "potential_cube_adv";
}
static int64_t maple_item_sell_price(const MapleItemDef& it) {
    if (it.key == "earring_snail") return 8000;  // 蝸牛殼耳環：紅寶王3%掉落
    if (it.key == "wpn_rod_club")  return 15000; // 原始人棒槌：樹妖王1%掉落
    if (it.key.rfind("wpn_underworld_", 0) == 0) return 3000; // 冥界武器系列：冥界幽靈10%掉落
    if (it.key == "arm_underworld_clothes")      return 6000;  // 冥界套服：冥界幽靈3%掉落
    if (it.key == "wpn_golden_staff")            return 20000; // 黃金杖：殭屍猴王5%掉落
    if (it.key == "wpn_wolf_fang")               return 15000; // 狼牙：雪山巨狼5%掉落
    if (it.price > 0) return (int64_t)std::ceil(it.price * 0.4);
    return 1000; // 其他沒設售價、也沒特別列出的道具的保底售價
}
// 強化過的裝備，卷軸疊加的加成額外折算的售價（每點主/攻/副屬性 300 瘋幣，簡單估一個數字）
static int64_t maple_enh_extra_sell_value(const MapleEnhItem& e) {
    int64_t v = (int64_t)(e.add_atk + e.add_primary + e.add_secondary
                         + e.add_str + e.add_dex + e.add_int + e.add_luk) * 300;
    return v < 0 ? 0 : v; // 炎珠可能把四維洗成負的，折算售價不能倒扣
}
// 帶正負號的整數文字：+3／-3／+0
static std::string maple_signed(int v) { return (v >= 0 ? "+" : "") + std::to_string(v); }
// 強化實例累積的加成文字（含全屬性卷軸的力/敏/智/幸、潛能三行）
static std::string maple_enh_bonus_text(const MapleEnhItem& e) {
    std::string t;
    if (e.add_atk)       t += "攻擊力+" + std::to_string(e.add_atk) + " ";
    if (e.add_primary)   t += "主屬性+" + std::to_string(e.add_primary) + " ";
    if (e.add_secondary) t += "副屬性+" + std::to_string(e.add_secondary) + " ";
    if (e.add_str)       t += "力量" + maple_signed(e.add_str) + " ";
    if (e.add_dex)       t += "敏捷" + maple_signed(e.add_dex) + " ";
    if (e.add_int)       t += "智力" + maple_signed(e.add_int) + " ";
    if (e.add_luk)       t += "幸運" + maple_signed(e.add_luk) + " ";
    if (!t.empty() && t.back() == ' ') t.pop_back();
    if (e.pot1_type >= 0 || e.pot2_type >= 0 || e.pot3_type >= 0) {
        if (!t.empty()) t += "\n";
        t += "🔮" + std::string(MAPLE_POT_GRADE_NAME[e.pot_grade]) + "：";
        std::vector<std::string> lines;
        if (e.pot1_type >= 0) lines.push_back(maple_pot_line_text(e.pot1_type, e.pot1_value, e.pot1_sub) + (e.pot1_locked ? "🔒" : ""));
        if (e.pot2_type >= 0) lines.push_back(maple_pot_line_text(e.pot2_type, e.pot2_value, e.pot2_sub) + (e.pot2_locked ? "🔒" : ""));
        if (e.pot3_type >= 0) lines.push_back(maple_pot_line_text(e.pot3_type, e.pot3_value, e.pot3_sub) + (e.pot3_locked ? "🔒" : ""));
        for (size_t i = 0; i < lines.size(); i++) t += (i ? "、" : "") + lines[i];
    }
    return t;
}
static bool maple_enh_has_bonus(const MapleEnhItem& e) {
    return e.add_atk || e.add_primary || e.add_secondary || e.add_str || e.add_dex || e.add_int || e.add_luk
        || e.pot1_type >= 0 || e.pot2_type >= 0 || e.pot3_type >= 0;
}

// 目前裝備武器的類型（法杖/大劍/弓...），未裝備武器回傳空字串
static std::string maple_weapon_type(const MapleCharacter& c) {
    const MapleItemDef* w = maple_find_item(maple_equipped_key(c, "weapon"));
    return (w && w->slot == "weapon") ? w->weapon_type : std::string();
}
// 目前裝備武器對應的武器類型 key（gsword/staff/claw/dagger/xbow/bow/gun/knuckle），用來找對應的武器精通/領悟/快速武器技能
static std::string maple_current_weapon_type_key(const MapleCharacter& c) {
    std::string cn = maple_weapon_type(c);
    if (cn.empty()) return "";
    for (auto& wt : MAPLE_WEAPON_TYPES) if (wt.type_cn == cn) return wt.type_key;
    return "";
}
// 一階更快的攻速（秒／下）：90→75→60→45→30，已經是最快就不變
static int maple_atk_speed_one_tier_faster(int sec) {
    static const int TIERS[] = {90, 75, 60, 45, 30}; // 慢→快，索引越大越快
    for (int i = 0; i < 5; i++)
        if (TIERS[i] == sec) return TIERS[std::min(4, i + 1)]; // 往「快」的方向移一階
    return sec;
}

// 最終極速（四轉，狙擊手線）：5級各自獨立的效果表，不是平滑公式
// 自身攻速階數（1~5級分別：1/1/2/2/2 階）
static int maple_final_velocity_self_stages(int lvl) {
    static const int T[6] = {0,1,1,2,2,2};
    if (lvl < 0) lvl = 0; if (lvl > 5) lvl = 5;
    return T[lvl];
}
// 隊友攻速階數（1~5級分別：0/1/1/1/2 階）
static int maple_final_velocity_team_stages(int lvl) {
    static const int T[6] = {0,0,1,1,1,2};
    if (lvl < 0) lvl = 0; if (lvl > 5) lvl = 5;
    return T[lvl];
}
// 3級限定的代價：自身攻擊間隔額外 +8 秒（4級起這個代價就消失了）
static int maple_final_velocity_penalty(int lvl) { return lvl == 3 ? 8 : 0; }

// 鬥氣爆發（四轉，十字軍線）：攻速階段代價，1~3級4階、4~7級3階、8~10級2階；
// 攻速階梯每階固定15秒（90/75/60/45/30），代價直接用「階數×15秒」換算，不受攻速下限保護，只有選用鬥氣爆發當目前攻擊技能時才生效
static int maple_crusader4_burst_penalty_stages(int lvl) {
    if (lvl <= 0) return 0;
    if (lvl <= 3) return 4;
    if (lvl <= 7) return 3;
    return 2;
}

// 目前裝備武器的攻速（秒／下）；未裝備武器則用預設；點滿「快速武器」永久快一階；
// 冰雷點滿「魔力強化」再額外快一階（跟快速法杖疊加）；最終極速：自身／隊友取較高階數再疊加（階梯封頂30秒不變）
// team_fv_lvl：首領突襲戰／野外首領團隊用，隊伍裡最終極速的最高等級，沒有就傳0（自己吃自己的就好）
static int maple_atk_speed_sec(const MapleCharacter& c, double team_fv_lvl = 0.0) {
    const MapleItemDef* w = maple_find_item(maple_equipped_key(c, "weapon"));
    int base = (w && w->slot == "weapon") ? w->atk_speed_sec : MAPLE_ATK_SPEED_DEFAULT_SEC;
    std::string tk = maple_current_weapon_type_key(c);
    if (!tk.empty() && maple_skill_maxed(c, "wq_" + tk)) {
        base = maple_atk_speed_one_tier_faster(base);
        if (tk == "bow") base = maple_atk_speed_one_tier_faster(base); // 快速弓額外多快一階（共兩階），補償弓天生攻擊力比弩低
    }
    if (maple_skill_maxed(c, "mana_boost_ice")) base = maple_atk_speed_one_tier_faster(base);
    // 狼牙：裝備這把拳套時，使用「雙飛閃」攻速額外快一階
    if (c.adv_atk_skill == "double_throw" && maple_equipped_key(c, "weapon") == "wpn_wolf_fang")
        base = maple_atk_speed_one_tier_faster(base);
    // 無雙劍舞：直接跳到攻速階梯最快階（不論大劍疊了幾階都封頂在這），定位是英雄線最快速的刷怪技能
    // （鬥氣爆發才是犧牲速度換爆發的打王技能；黑暗劍故意不給這個加成，讓它在突襲首領戰還有空間吃隊友「最終極速」團隊加成）
    if (c.adv_atk_skill == "crusader4_dance") base = 30;
    int fv_stages = std::max(maple_final_velocity_self_stages(maple_skill_level(c, "xbow_ranger4_speed")),
                             maple_final_velocity_team_stages((int)team_fv_lvl));
    for (int i = 0; i < fv_stages; i++) base = maple_atk_speed_one_tier_faster(base);
    return base;
}

// 已裝備道具在某能力值上的加總；excl_slot 指定的部位不計入（""＝全部計入）
static int maple_equip_stat_bonus_excl(const MapleCharacter& c, const std::string& stat,
                                       const std::string& excl_slot) {
    int total = 0;
    const MapleJobDef& j = maple_job_of(c);
    static const char* slots[] = {"weapon","offhand","earring","ring","ring2","necklace","helmet","glove","clothes","shoes"};
    for (auto* s : slots) {
        if (excl_slot == s) continue;
        const MapleItemDef* it = maple_find_item(maple_equipped_key(c, s));
        if (!it) continue;
        if      (stat == "str") total += it->str_bonus;
        else if (stat == "dex") total += it->dex_bonus;
        else if (stat == "int") total += it->int_bonus;
        else                    total += it->luk_bonus;
        // 防具的「主／副屬性」加成依穿戴者職業對應
        if (stat == j.primary_stat)   total += it->primary_generic;
        if (stat == j.secondary_stat) total += it->secondary_generic;
        // 強化卷軸累積的主／副屬性，以及「全屬性」卷軸累積的四維原始加成
        if (const MapleEnhItem* e = maple_equipped_enh(c, s)) {
            if (stat == j.primary_stat)   total += e->add_primary;
            if (stat == j.secondary_stat) total += e->add_secondary;
            if      (stat == "str") total += e->add_str;
            else if (stat == "dex") total += e->add_dex;
            else if (stat == "int") total += e->add_int;
            else                    total += e->add_luk;
            // 潛能「隨機屬性+flat」：力/敏/智/幸四選一，不分主副屬性
            total += (int)maple_pot_stat_value(e, POT_RANDSTAT_FLAT, maple_pot_sub_for_stat(stat));
        }
    }
    return total;
}
// 所有已裝備道具在某個能力值上的加總
static int maple_equip_stat_bonus(const MapleCharacter& c, const std::string& stat) {
    return maple_equip_stat_bonus_excl(c, stat, "");
}

// 武器領悟加成：每級主屬性+2、副屬性+1。固定加成，不看目前裝備什麼武器（也不用裝武器）
static int maple_weapon_enlighten_bonus(const MapleCharacter& c, const std::string& stat) {
    int lvl = 0;
    for (auto& sd : MAPLE_SKILLS)
        if (sd.key.rfind("we_", 0) == 0) lvl += maple_skill_level(c, sd.key);
    if (lvl <= 0) return 0;
    const MapleJobDef& j = maple_job_of(c);
    if (stat == j.primary_stat)   return lvl * 2;
    if (stat == j.secondary_stat) return lvl * 1;
    return 0;
}

// 女神祝福：只對「自己分配的能力值」加成（不含裝備等外部加成），無條件捨去
static int maple_god_blessing_bonus(const MapleCharacter& c, const std::string& stat) {
    double pct = maple_buff_value(c, "god_blessing");
    if (pct <= 0) return 0;
    return (int)(maple_stat_alloc(c, stat) * pct / 100.0);
}

// 能力值總和（自己分配 + 裝備加成 + 武器領悟 + 女神祝福 + 潛能「隨機屬性%」，力/敏/智/幸四選一）
static int maple_stat_value(const MapleCharacter& c, const std::string& stat) {
    int base = maple_stat_alloc(c, stat) + maple_equip_stat_bonus(c, stat) + maple_weapon_enlighten_bonus(c, stat)
             + maple_god_blessing_bonus(c, stat);
    double pct = maple_pot_stat_total(c, POT_RANDSTAT_PCT, maple_pot_sub_for_stat(stat));
    if (pct > 0) base = (int)std::ceil(base * (1.0 + pct / 100.0));
    return base < 0 ? 0 : base; // 炎珠可能讓裝備的屬性加成變負，總屬性最低算 0
}

// 顯示用：「總和 (自己+裝備)」；女神祝福歸在「裝備」那一側顯示，不列入自己分配的那個數字裡；沒有額外加成時只顯示總和
static std::string maple_stat_breakdown(const MapleCharacter& c, const std::string& stat) {
    int a = maple_stat_alloc(c, stat);
    int e = maple_equip_stat_bonus(c, stat) + maple_weapon_enlighten_bonus(c, stat) + maple_god_blessing_bonus(c, stat);
    if (e == 0) return std::to_string(a);
    return std::to_string(a + e) + " (" + std::to_string(a) + "+" + std::to_string(e) + ")";
}

static void maple_set_equipped(MapleCharacter& c, const std::string& slot, const std::string& key) {
    if      (slot == "weapon")   c.eq_weapon   = key;
    else if (slot == "offhand")  c.eq_offhand  = key;
    else if (slot == "earring")  c.eq_earring  = key;
    else if (slot == "ring")     c.eq_ring     = key;
    else if (slot == "ring2")    c.eq_ring2    = key;
    else if (slot == "necklace") c.eq_necklace = key;
    else if (slot == "helmet")   c.eq_helmet   = key;
    else if (slot == "glove")    c.eq_glove    = key;
    else if (slot == "clothes")  c.eq_clothes  = key;
    else if (slot == "shoes")    c.eq_shoes    = key;
}

// 角色的一轉基準職業（二轉回傳其父職業；初心者回傳 "beginner"）
static std::string maple_base_job(const MapleCharacter& c) {
    const MapleJobDef& j = maple_job_of(c);
    if (j.tier == 2) return j.parent;
    if (j.tier == 3) {
        const MapleJobDef* j2 = maple_find_job(j.parent); // 二轉父職業
        return (j2 && !j2->parent.empty()) ? j2->parent : j.parent;
    }
    return j.key;
}
// 角色目前的二轉基準職業（三轉角色回傳其二轉父職業；二轉角色回傳自己；一轉/初心者回傳空字串）
static std::string maple_tier2_base_job(const MapleCharacter& c) {
    const MapleJobDef& j = maple_job_of(c);
    if (j.tier == 3) return j.parent;
    if (j.tier == 2) return j.key;
    return "";
}

// ─── 假人夥伴 ───────────────────────────────────────────────────────────────
// 冒險時可以帶上一個假人夥伴，租借其中一個buff給自己（固定滿級效果，不吃玩家自己的技能等級）；
// 突襲首領房間則是隊長可以選擇帶上假人頂替一個位置（佔1個名額），假人會提供跟冒險租借同一個buff給全隊，
// 自己的DPS則是房間內其他真人隊員裡最低DPS的80%（見 maple_raid_team_total_dps_locked）。
// 每次租借固定7天，到期後視為沒有租借，要再付費才能續租（續租/換buff都是同一個動作：付全額、重算到期時間）。
static const int64_t MAPLE_COMPANION_RENT_SECS = 7 * 86400;
struct MapleCompanionBuffDef {
    std::string key, name, desc;
    int64_t price;
    bool mage_only; // 只有法師系（冰雷/僧侶/冰雷魔導士/祭司）可以租借
};
static const std::vector<MapleCompanionBuffDef> MAPLE_COMPANION_BUFFS = {
    {"haste",              "速度激發", "攻擊間隔 -1.5 秒（速度激發滿級效果的一半，只在冒險生效）", 200000, false},
    {"angel_blessing",     "天使祝福", "攻擊力 +2.5、爆擊率 +12.5%（天使祝福滿級效果的一半，只在冒險生效）", 220000, false},
    {"bishop_prayer",      "祈禱",     "冒險經驗 +25%（祈禱滿級加成的一半，只在冒險生效）", 300000, false},
    {"knight_magic_break", "魔防消除", "總傷害 +10%（魔防消除滿級效果的一半，只有法師系可以租借，只在冒險生效）", 260000, true},
    {"snow_crystal",       "飄雪結晶", "攻擊力 +20（固定值，加的是攻擊力不是傷害%，只在冒險生效）",    60000,  false},
    {"crusader_encourage", "激勵",     "首領傷害 +10%、攻擊力 +5（激勵滿級效果的一半，首領傷害只在突襲首領生效，其餘效果只在冒險生效）", 260000, false},
    {"xbow_ranger4_crit",  "會心之眼", "攻擊技能係數額外 +30%、爆擊傷害+10%、爆擊機率+5%（會心之眼滿級效果的一半，冒險與突襲首領都生效，突襲時給全隊）", 300000, false},
    {"xbow_ranger4_speed", "最終極速", "自身攻速額外+1階（最終極速滿級隊友效果的一半，冒險與突襲首領都生效，突襲時給全隊）", 260000, false},
    {"il_wizard4_resist_hell", "抗擊地獄", "地圖本身已有屬性弱點標記時，屬性攻擊額外+12.5%傷害（抗擊地獄滿級效果的一半；突襲首領時給全隊2.5級抗擊地獄）", 280000, false},
};
// 擁有者帳號（NOTIFY_USER_ID）租借假人夥伴免費
static bool maple_companion_is_free(dpp::snowflake uid) {
    return !cfg.notify_user_id.empty() && std::to_string((uint64_t)uid) == cfg.notify_user_id;
}
static const MapleCompanionBuffDef* maple_find_companion_buff(const std::string& key) {
    for (auto& b : MAPLE_COMPANION_BUFFS) if (b.key == key) return &b;
    return nullptr;
}
// 這個角色現在能不能選某個假人buff（職業限制；魔防消除只有法師系）
// 假人租借門檔：這個companion buff背後的技能是哪個轉職層級，決定要等級幾才能租借——
// 四轉(job4)技能需要110級、三轉技能需要60級，二轉/一轉/沒有對應技能(例如飄雪結晶)不限等級
static int maple_companion_min_level(const std::string& key) {
    const MapleSkillDef* sd = maple_find_skill(key);
    if (!sd) return 0;
    const MapleJobDef* j = maple_find_job(sd->job);
    if (!j) return 110; // job4類key(xbow_ranger4/il_wizard4/...)不在MAPLE_JOBS裡，代表是四轉技能
    return j->tier == 3 ? 60 : 0;
}
static bool maple_companion_buff_allowed(const MapleCharacter& c, const std::string& key) {
    const MapleCompanionBuffDef* b = maple_find_companion_buff(key);
    if (!b) return false;
    if (b->mage_only && maple_base_job(c) != "mage") return false;
    if (c.level < maple_companion_min_level(key)) return false;
    return true;
}
// 某個假人buff的到期時間（沒買過＝0）
static time_t maple_companion_owned_until(const MapleCharacter& c, const std::string& key) {
    auto it = c.companion_owned.find(key);
    return it == c.companion_owned.end() ? 0 : it->second;
}
// 這個buff是否已購買且還沒到期（每個buff各自購買、各自計時7天，期限內可以隨意切換使用）
static bool maple_companion_owns(const MapleCharacter& c, const std::string& key) {
    return maple_companion_owned_until(c, key) > time(nullptr);
}
// 角色目前使用中的假人buff（沒選、該buff已到期、或失去資格例如魔防消除但不再是法師系，都視為沒有使用）
static const MapleCompanionBuffDef* maple_companion_active(const MapleCharacter& c) {
    if (c.companion_buff.empty()) return nullptr;
    if (!maple_companion_owns(c, c.companion_buff)) return nullptr;
    if (!maple_companion_buff_allowed(c, c.companion_buff)) return nullptr;
    return maple_find_companion_buff(c.companion_buff);
}
// 冒險用：天使祝福租借時的「虛擬等級」覆寫值（跟首領突襲戰的隊伍天使祝福共用同一個 angel_override 參數）
static double maple_companion_angel_override(const MapleCharacter& c) {
    const MapleCompanionBuffDef* b = maple_companion_active(c);
    return (b && b->key == "angel_blessing") ? 2.5 : -1.0;
}
// 冒險用：速度激發租借時的「虛擬等級」覆寫值（跟首領突襲戰的隊伍速度激發共用同一個 team_haste_lvl 參數）
// 15.0 × 0.1 = -1.5秒（速度激發滿級-3秒的一半，租借只拿到一半效果）
static double maple_companion_haste_override(const MapleCharacter& c) {
    const MapleCompanionBuffDef* b = maple_companion_active(c);
    return (b && b->key == "haste") ? 15.0 : 0.0;
}
// 冒險用：飄雪結晶租借時額外的武器攻擊力（跟陣營攻擊力一樣，是「攻擊力」不是「傷害%」，會被屬性係數放大）
static int maple_companion_snowcrystal_bonus(const MapleCharacter& c) {
    const MapleCompanionBuffDef* b = maple_companion_active(c);
    return (b && b->key == "snow_crystal") ? 20 : 0;
}
// 冒險用：魔防消除租借時的總傷害%加成（只在冒險生效；首領突襲戰的版本走假人隊伍buff那一套，見下方 raid 部分）
static double maple_companion_magicbreak_pct(const MapleCharacter& c) {
    const MapleCompanionBuffDef* b = maple_companion_active(c);
    return (b && b->key == "knight_magic_break") ? 10.0 : 0.0;
}
// 冒險用：祈禱租借時的經驗%加成（滿級祈禱+50%的一半）
static double maple_companion_prayer_exp_pct(const MapleCharacter& c) {
    const MapleCompanionBuffDef* b = maple_companion_active(c);
    return (b && b->key == "bishop_prayer") ? 25.0 : 0.0;
}
// 冒險／突襲用：激勵租借時的「虛擬等級」覆寫值（滿級20的一半，跟天使祝福的 override 用法一樣）
static double maple_companion_encourage_override(const MapleCharacter& c) {
    const MapleCompanionBuffDef* b = maple_companion_active(c);
    return (b && b->key == "crusader_encourage") ? 10.0 : -1.0;
}
// 冒險用：會心之眼租借時的覆寫「等級」（滿級10的一半＝5級，對應係數+30%／爆擊傷害+10%／爆擊機率+5%）
static double maple_companion_crit_eye_override(const MapleCharacter& c) {
    const MapleCompanionBuffDef* b = maple_companion_active(c);
    return (b && b->key == "xbow_ranger4_crit") ? 5.0 : -1.0;
}
// 冒險用：最終極速租借時的「虛擬等級」覆寫值（傳給 maple_final_velocity_team_stages，2級對應1階，是滿級隊友2階的一半）
static double maple_companion_fv_override(const MapleCharacter& c) {
    const MapleCompanionBuffDef* b = maple_companion_active(c);
    return (b && b->key == "xbow_ranger4_speed") ? 2.0 : 0.0;
}
// 冒險用：抗擊地獄租借時的「虛擬等級」覆寫值（滿級5的一半＝2.5），跟自己實際投資的等級取較高（見 maple_adv_resist_hell_lvl）
static double maple_companion_resist_hell_override(const MapleCharacter& c) {
    const MapleCompanionBuffDef* b = maple_companion_active(c);
    return (b && b->key == "il_wizard4_resist_hell") ? 2.5 : 0.0;
}
// 冒險用：目前可用的抗擊地獄等級＝自己投資的等級跟租借假人取較高（冒險沒有「隊伍」概念，不能像突襲/野王那樣掃全隊最高）
static double maple_adv_resist_hell_lvl(const MapleCharacter& c) {
    return std::max((double)maple_skill_level(c, "il_wizard4_resist_hell"), maple_companion_resist_hell_override(c));
}

// ─── 技能點數投入的等級限制 ─────────────────────────────────────────────────
// 這技能是不是「二轉技能」：武器精通/領悟/快速武器（wm_/we_/wq_ 開頭，共用武器所以掛在一轉父職業上顯示）
// 或掛在二轉職業(tier==2)本身的職業專屬技能。跟顯示用的 job tag 無關，因為共用武器技能顯示時掛在一轉職業上。
static bool maple_skill_is_tier2(const MapleSkillDef& sd) {
    if (sd.key.rfind("wm_", 0) == 0 || sd.key.rfind("we_", 0) == 0 || sd.key.rfind("wq_", 0) == 0) return true;
    const MapleJobDef* j = maple_find_job(sd.job);
    return j && j->tier == 2;
}
// 這技能是不是「三轉技能」（目前三轉技能都直接掛在各自的三轉職業key上，沒有共用武器技能那一套）
static bool maple_skill_is_tier3(const MapleSkillDef& sd) {
    const MapleJobDef* j = maple_find_job(sd.job);
    return j && j->tier == 3;
}
// 初心者技能已投入點數總和
static int maple_beginner_sp_spent(const MapleCharacter& c) {
    int total = 0;
    for (auto& s : MAPLE_SKILLS) if (s.job == "beginner") total += maple_skill_level(c, s.key);
    return total;
}
// 一轉技能（不含掛在一轉職業上顯示的二轉共用武器技能）已投入點數總和，依角色目前的一轉基準職業計算
static int maple_tier1_sp_spent(const MapleCharacter& c) {
    std::string base = maple_base_job(c);
    int total = 0;
    for (auto& s : MAPLE_SKILLS) {
        if (s.job != base || maple_skill_is_tier2(s)) continue;
        total += maple_skill_level(c, s.key);
    }
    return total;
}
// 二轉技能已投入點數總和：該二轉職業專屬技能＋武器精通／領悟／快速武器（不管掛在一轉還是二轉職業上顯示）
static int maple_tier2_sp_spent(const MapleCharacter& c) {
    if (maple_tier2_base_job(c).empty()) return 0;
    int total = 0;
    for (auto& s : MAPLE_SKILLS) {
        if (!maple_skill_is_tier2(s) || !maple_skill_visible(c, s.job)) continue;
        total += maple_skill_level(c, s.key);
    }
    return total;
}
static const int MAPLE_TIER1_UNLOCK_BEGINNER_SP = 6;  // 一轉技能：初心者技能至少投入6點才能點
static const int MAPLE_TIER2_UNLOCK_TIER1_SP     = 20; // 二轉技能：一轉技能至少投入20點（滿級）才能點
// 二轉技能（含武器三技能）每個職業都是 40 點（冰雷 45 點），點滿 40 點才能點三轉
static const int MAPLE_TIER3_UNLOCK_TIER2_SP     = 40; // 三轉技能：二轉技能至少投入40點才能點
static const int MAPLE_TIER4_UNLOCK_TOTAL_SP     = 116; // 四轉技能：總技能點數（不分轉職層級）至少投入116點才能點

// ─── 技能書：四轉技能(含女神祝福)要先消耗對應的母書才能投入點數 ──────────────────
// 母書解鎖到 min(10, 該技能滿級)；女神祝福另外有15/20級的進階書，使用時有成功率，失敗只是損失那本書，
// 不會扣掉已經點的等級，也不會讓已解鎖的上限倒退。沒列在這個表裡的技能（一轉～三轉）不受任何技能書限制。
struct MapleSkillBookDef {
    std::string skill_key;
    std::string base_item;    // 母書
    std::string tier15_item;  // 空＝沒有這一階（目前只有女神祝福用到）
    double      tier15_pct = 0;
    std::string tier20_item;
    double      tier20_pct = 0;
};
static const std::vector<MapleSkillBookDef> MAPLE_SKILL_BOOKS = {
    {"god_blessing",           "etc_book_god_blessing", "etc_book_god_blessing15", 55.0, "etc_book_god_blessing20", 30.0},
    {"xbow_ranger4_speed",     "etc_book_final_velocity"},
    {"xbow_ranger4_rest",      "etc_book_retreat_plus"},
    {"xbow_ranger4_crit",      "etc_book_crit_eye"},
    {"ranger4_crit",           "etc_book_crit_eye"}, // 跟xbow線共用同一本書（同一個技能效果）
    {"xbow_ranger4_snipe",     "etc_book_xbow_snipe"},
    {"ranger4_deathmark",      "etc_book_deathmark"},
    {"ranger4_reload",         "etc_book_reload"},
    {"ranger4_snipe",          "etc_book_ranger_snipe"},
    {"crusader4_dance",        "etc_book_dance"},
    {"crusader4_burst",        "etc_book_burst"},
    {"crusader4_descent",      "etc_book_descent"},
    {"knight4_holy_enchant",   "etc_book_holy_enchant"},
    {"knight4_shockwave",      "etc_book_shockwave"},
    {"knight4_divine_strike",  "etc_book_divine_strike"},
    {"knight4_shield_mastery", "etc_book_shield_mastery"},
    {"il_wizard4_resist_hell",       "etc_book_resist_hell"},
    {"il_wizard4_firestorm",         "etc_book_firestorm"},
    {"il_wizard4_lightning_needle",  "etc_book_lightning_needle"},
    {"il_wizard4_freeze",            "etc_book_freeze"},
    {"bishop4_wrath",                "etc_book_wrath", "etc_book_wrath15", 55.0, "etc_book_wrath20", 30.0}, // 滿級20，超過15要20書
    {"bishop4_purify",               "etc_book_purify"},
    {"bishop4_revive",               "etc_book_revive"},
    {"bishop4_shield",               "etc_book_bishop_shield"},
    {"bishop4_grace",                "etc_book_grace"},
    {"dart_kid4_triple",             "etc_book_triple", "etc_book_triple15", 55.0}, // 滿級15，超過10要15書
    {"dart_kid4_taunt",              "etc_book_taunt"},
    {"dart_kid4_poison",             "etc_book_poison_kill"}, // 夜使者/暗夜行者的飛毒殺共用同一本書（飛毒殺+才是另一本）
    {"dart_kid4_invis",              "etc_book_invis"},
    {"dagger_kid4_fatal",            "etc_book_fatal"},
    {"dagger_kid4_toxin",            "etc_book_toxin"},
    {"dagger_kid4_poisonplus",       "etc_book_poisonplus"},
    {"dagger_kid4_rain",             "etc_book_rain"},
    {"dagger_kid4_sword_poison",     "etc_book_poison_kill"}, // 跟夜使者的飛毒殺共用同一本書
    {"dagger_kid4_sword_fatal",      "etc_book_fatal"}, // 跟蝮蛇的致命暗殺共用同一本書
    {"dagger_kid4_sword_followup",   "etc_book_followup"},
    {"dagger_kid4_sword_taunt",      "etc_book_taunt"}, // 跟夜使者的挑釁共用同一本書
};
static const MapleSkillBookDef* maple_find_skill_book(const std::string& skill_key) {
    for (auto& b : MAPLE_SKILL_BOOKS) if (b.skill_key == skill_key) return &b;
    return nullptr;
}
// 這個道具key是不是某個技能書；回傳 {對應技能key, 階層0/15/20}，不是技能書就回傳空字串
static std::pair<std::string,int> maple_skill_book_item_target(const std::string& item_key) {
    for (auto& b : MAPLE_SKILL_BOOKS) {
        if (b.base_item == item_key) return {b.skill_key, 0};
        if (b.tier15_item == item_key) return {b.skill_key, 15};
        if (b.tier20_item == item_key) return {b.skill_key, 20};
    }
    return {std::string(), 0};
}
// 同上，但共用書（例如會心之眼、飛毒殺）優先對應到「這個角色職業看得到」的那個技能；都不是自己職業的就回傳第一個
static std::pair<std::string,int> maple_skill_book_item_target(const MapleCharacter& c, const std::string& item_key) {
    for (auto& b : MAPLE_SKILL_BOOKS) {
        int tier = b.base_item == item_key ? 0 : b.tier15_item == item_key ? 15 : b.tier20_item == item_key ? 20 : -1;
        if (tier < 0) continue;
        const MapleSkillDef* sd = maple_find_skill(b.skill_key);
        if (sd && maple_skill_visible(c, sd->job)) return {b.skill_key, tier};
    }
    return maple_skill_book_item_target(item_key);
}
// 這個技能目前解鎖到的等級上限（0＝完全沒解鎖，不能投點；不受技能書限制的技能直接回傳該技能滿級）
static int maple_skill_book_cap(const MapleCharacter& c, const std::string& skill_key) {
    if (!maple_find_skill_book(skill_key)) {
        const MapleSkillDef* sd = maple_find_skill(skill_key);
        return sd ? sd->max_level : 0;
    }
    auto it = c.skill_book_cap.find(skill_key);
    return it != c.skill_book_cap.end() ? it->second : 0;
}
// 這個技能目前的「轉職層級門檻」是否已經滿足（不管技能書、不管是否還有剩餘點數／滿級）
static bool maple_skill_tier_ok(const MapleCharacter& c, const MapleSkillDef& sd) {
    if (sd.job == "beginner") return true;
    // 四轉：完成「上交方塊濃縮液」且總共投入至少116點技能點才能點（通用的job4，或自己三轉職業專屬的那組）
    if (sd.job == "job4" || sd.job == maple_job4_class_key(c))
        return c.job4_stage >= 4 && maple_sp_spent(c) >= MAPLE_TIER4_UNLOCK_TOTAL_SP;
    if (maple_skill_is_tier3(sd))
        return maple_job_of(c).tier == 3 && maple_tier2_sp_spent(c) >= MAPLE_TIER3_UNLOCK_TIER2_SP;
    if (maple_skill_is_tier2(sd))
        return maple_job_of(c).tier >= 2 && maple_tier1_sp_spent(c) >= MAPLE_TIER2_UNLOCK_TIER1_SP;
    return maple_beginner_sp_spent(c) >= MAPLE_TIER1_UNLOCK_BEGINNER_SP;
}
// 這個技能目前是否可以投入點數（除了「還有剩餘點數、還沒滿級」以外的額外限制）
static bool maple_skill_unlockable(const MapleCharacter& c, const MapleSkillDef& sd) {
    if (!maple_skill_tier_ok(c, sd)) return false;
    if (maple_find_skill_book(sd.key)) // 需要技能書的技能：目前等級要低於書本解鎖的上限
        return maple_skill_level(c, sd.key) < maple_skill_book_cap(c, sd.key);
    return true;
}
// 消耗母書解鎖技能可以投點；呼叫前需持有 data_mutex
static bool maple_skill_book_unlock_locked(MapleCharacter& c, const std::string& skill_key, std::string& err) {
    const MapleSkillBookDef* b = maple_find_skill_book(skill_key);
    const MapleSkillDef* sd = maple_find_skill(skill_key);
    if (!b || !sd) { err = "這個技能不需要技能書。"; return false; }
    if (!maple_skill_visible(c, sd->job)) { err = "這不是你職業的技能書，無法使用。"; return false; }
    if (maple_skill_book_cap(c, skill_key) > 0) { err = "已經解鎖過了。"; return false; }
    if (!maple_skill_tier_ok(c, *sd)) { err = "轉職階段還沒到，目前還不能點這個技能，無法先吃書。"; return false; }
    auto it = c.equipment.find(b->base_item);
    if (it == c.equipment.end() || it->second <= 0) {
        const MapleItemDef* bi = maple_find_item(b->base_item);
        err = "你沒有「" + (bi ? bi->name : b->base_item) + "」，無法解鎖。";
        return false;
    }
    it->second--; if (it->second <= 0) c.equipment.erase(it);
    c.skill_book_cap[skill_key] = std::min(10, sd->max_level);
    return true;
}
// 使用進階技能書嘗試提升上限（目前只有女神祝福15/20）；失敗只損失那本書，不影響已解鎖等級／已投點數。呼叫前需持有 data_mutex
static bool maple_skill_book_tier_up_locked(MapleCharacter& c, const std::string& skill_key, int target_tier,
                                            bool& success, std::string& err) {
    const MapleSkillBookDef* b = maple_find_skill_book(skill_key);
    if (!b) { err = "這個技能沒有技能書設定。"; return false; }
    if (const MapleSkillDef* sd = maple_find_skill(skill_key); !sd || !maple_skill_visible(c, sd->job)) {
        err = "這不是你職業的技能書，無法使用。"; return false;
    }
    std::string item_key; double pct = 0;
    int cur_cap = maple_skill_book_cap(c, skill_key);
    if (target_tier == 15) {
        if (b->tier15_item.empty()) { err = "這個技能沒有15級的技能書。"; return false; }
        if (cur_cap < 10) { err = "要先用母書解鎖才能用這本。"; return false; }
        if (cur_cap >= 15) { err = "已經解鎖到15級了。"; return false; }
        item_key = b->tier15_item; pct = b->tier15_pct;
    } else if (target_tier == 20) {
        if (b->tier20_item.empty()) { err = "這個技能沒有20級的技能書。"; return false; }
        if (cur_cap < 15) { err = "要先解鎖到15級才能用這本。"; return false; }
        if (cur_cap >= 20) { err = "已經解鎖到20級了。"; return false; }
        item_key = b->tier20_item; pct = b->tier20_pct;
    } else { err = "不支援的階層。"; return false; }
    auto it = c.equipment.find(item_key);
    if (it == c.equipment.end() || it->second <= 0) {
        const MapleItemDef* bi = maple_find_item(item_key);
        err = "你沒有「" + (bi ? bi->name : item_key) + "」。";
        return false;
    }
    it->second--; if (it->second <= 0) c.equipment.erase(it);
    static std::mt19937 book_rng(std::random_device{}());
    success = std::uniform_real_distribution<double>(0.0, 100.0)(book_rng) < pct;
    if (success) c.skill_book_cap[skill_key] = target_tier;
    return true;
}

// 玩家目前是否符合裝備該道具的需求（等級／主屬性／副屬性／職業，依目前職業判斷；武器領悟的固定加成也算）
// 屬性檢查會「扣掉該部位當前那件裝備的加成」再比：例如穿 150 武器需副屬性 150，
// 是看「脫掉現在的武器後、其他部位＋配點」夠不夠 150。
// target_slot：要裝到哪一格（戒指有兩格，要扣的是那一格目前的裝備）；空字串＝用道具本身的 slot
static bool maple_meets_requirement(const MapleCharacter& c, const MapleItemDef& item,
                                    const std::string& target_slot = "") {
    const MapleJobDef& j = maple_job_of(c);
    if (c.level < item.level_req) return false;
    const std::string& excl = target_slot.empty() ? item.slot : target_slot;
    int prim = maple_stat_alloc(c, j.primary_stat)
             + maple_equip_stat_bonus_excl(c, j.primary_stat,   excl)
             + maple_weapon_enlighten_bonus(c, j.primary_stat);
    int sec  = maple_stat_alloc(c, j.secondary_stat)
             + maple_equip_stat_bonus_excl(c, j.secondary_stat, excl)
             + maple_weapon_enlighten_bonus(c, j.secondary_stat);
    if (prim < item.primary_req)   return false;
    if (sec  < item.secondary_req) return false;
    // 指定能力值需求（例如奇型刀要力量100／敏捷80／智力60、桑拿服全屬性40）
    const std::pair<const char*, int> stat_reqs[] = {
        {"str", item.str_req}, {"dex", item.dex_req}, {"int", item.int_req}, {"luk", item.luk_req}};
    for (auto& [st, need] : stat_reqs)
        if (need > 0 && maple_stat_alloc(c, st) + maple_equip_stat_bonus_excl(c, st, excl) + maple_weapon_enlighten_bonus(c, st) < need) return false;
    // 副武器限定主武器（竹刀只能搭紙劍）
    if (!item.offhand_main_key.empty() && maple_equipped_key(c, "weapon") != item.offhand_main_key) return false;
    // job_req 可能是一轉職業key（武器）或二轉職業key（部分副武器，如魔導書限冰雷、聖典限僧侶）：
    // 一轉/當前職業/（三轉角色）二轉基準職業，三種都比對，確保三轉之後不會突然不能裝備
    if (!item.job_req.empty() && maple_base_job(c) != item.job_req && maple_job_of(c).key != item.job_req
        && maple_tier2_base_job(c) != item.job_req) return false;
    // 毒藥瓶：神偷轉職四轉時選了毒之菇媒介（蝮蛇）才能裝備，不是整個神偷職業都能用（另一個分支暗夜行者不能用）
    if (item.key == "oh_poison_vial_120" && (c.job != "dagger_kid" || c.job4_medium != "etc_poison_shroom")) return false;
    // 蝮蛇轉職後，舊神偷線的雙刀被毒藥瓶取代，不能再裝備
    if (item.key.rfind("oh_dualblade", 0) == 0 && c.job == "dagger_kid" && c.job4_medium == "etc_poison_shroom") return false;
    if (!item.offhand_wtypes.empty()) {
        std::string wt = maple_weapon_type(c);
        bool ok = false;
        for (auto& w : item.offhand_wtypes) if (w == wt) { ok = true; break; }
        if (!ok) return false;
    }
    return true;
}

// 換掉主武器後，如果目前穿著的副武器不再符合條件（主武器類型/職業不符了），自動卸下放回背包（強化實例則變回備用）。
// 呼叫時機：換裝/卸下「武器」部位之後（換其他部位不影響副武器的條件，不用呼叫）。呼叫前必須持有 data_mutex。
static void maple_auto_unequip_invalid_offhand_locked(MapleCharacter& c) {
    std::string oh_key = maple_equipped_key(c, "offhand");
    if (oh_key.empty()) return;
    const MapleItemDef* oh_item = maple_find_item(oh_key);
    if (oh_item && maple_meets_requirement(c, *oh_item)) return;
    std::string old_raw = maple_equipped_raw(c, "offhand");
    if (!maple_eq_is_enh(old_raw) && !old_raw.empty()) c.equipment[old_raw]++;
    maple_set_equipped(c, "offhand", "");
}

// 武器等裝備提供的攻擊力加總（未裝備武器時為0；含強化卷軸累積）
static int maple_total_atk(const MapleCharacter& c) {
    int total = 0;
    for (auto& slot : MAPLE_SLOTS) {
        auto* it = maple_find_item(maple_equipped_key(c, slot.key));
        if (it) total += it->atk_bonus;
        if (const MapleEnhItem* e = maple_equipped_enh(c, slot.key)) {
            total += e->add_atk;
            total += (int)maple_pot_line_value(e, POT_ATK_FLAT); // 潛能「攻擊力+」
        }
    }
    return total;
}

// 目前裝備的武器是否滿足此技能的武器要求（空要求＝任何武器甚至沒武器都行）
static bool maple_skill_weapon_ok(const MapleCharacter& c, const MapleSkillDef& sd) {
    if (sd.weapon_req.empty()) return true;
    std::string wt = maple_weapon_type(c);
    if (wt.empty()) return false;
    for (auto& req : sd.weapon_req) if (req == wt) return true;
    return false;
}

// 取得玩家目前選擇、且實際可用（已學會、轉職後仍看得到、武器符合）的攻擊技能；回傳 nullptr＝普通攻擊
static const MapleSkillDef* maple_current_atk_skill(const MapleCharacter& c) {
    if (c.adv_atk_skill.empty()) return nullptr;
    const MapleSkillDef* sd = maple_find_skill(c.adv_atk_skill);
    if (!sd) return nullptr;
    if (sd->type != "damage_fixed" && sd->type != "damage_coef") return nullptr;
    if (!maple_skill_visible(c, sd->job)) return nullptr;
    int lvl = maple_skill_level(c, sd->key);
    if (lvl <= 0) return nullptr;
    if (!maple_skill_weapon_ok(c, *sd)) return nullptr;
    return sd;
}

// 武器精通：影響下限公式的熟練度＝基礎 10% ＋ 每級 5%（依目前裝備的武器類型找對應技能）
static double maple_eff_weapon_mastery(const MapleCharacter& c) {
    std::string tk = maple_current_weapon_type_key(c);
    double bonus = tk.empty() ? 0.0 : maple_buff_value(c, "wm_" + tk) / 100.0;
    return 0.10 + bonus;
}
// 二轉／三轉職業技能對「總傷害」的加成百分比（狂躁／屬性賦予／龍魂箭／魔防消除／魔法反射／影分身／騎士附魔），套用在最終傷害上，跟選用哪種攻擊方式無關
static double maple_job_dmg_pct_bonus(const MapleCharacter& c) {
    double pct = maple_buff_value(c, "frenzy_berserker")
               + maple_buff_value(c, "element_page")
               + maple_buff_value(c, "dragon_arrow_hunter")
               + maple_buff_value(c, "dragon_arrow_xbow")
               + maple_buff_value(c, "knight_magic_break")
               + maple_buff_value(c, "bishop_reflect")
               + maple_buff_value(c, "dart_kid_clone");
    // 騎士附魔五選一（火/冰/雷屬性附魔／聖光附魔／不使用），同時只有選中的那一個生效，不選就沒有這層不分地區的加成
    if (c.knight4_enchant_choice == "knight_enchant_fire")       pct += maple_buff_value(c, "knight_enchant_fire");       // 每級+1%，滿級+10%
    else if (c.knight4_enchant_choice == "knight_enchant_ice")   pct += maple_buff_value(c, "knight_enchant_ice");        // 每級+1%，滿級+10%
    else if (c.knight4_enchant_choice == "knight_enchant_lightning") pct += maple_buff_value(c, "knight_enchant_lightning"); // 每級+1%，滿級+10%
    else if (c.knight4_enchant_choice == "knight4_holy_enchant") pct += maple_buff_value(c, "knight4_holy_enchant"); // 每級+2%，滿級+20%
    return pct / 100.0;
}
// 「會心之眼」系列：每個四轉職業各自有一份同名同效果的技能（目前：狙擊手線 xbow_ranger4_crit、遊俠線 ranger4_crit），
// 三個效果都跟「等級」直接掛鉤（不再是技能係數式的 value×8）：技能係數+6%/級(滿級+60%)、爆擊傷害+2%/級(滿級+20%)、
// 爆擊機率+1%/級(滿級+10%)；係數那塊不算在 maple_job_dmg_pct_bonus 那個「最終傷害乘區」裡。
// 之後每設計一個職業、如果也有這個技能，就把 key 加進這個列表。
static const std::vector<std::string>& maple_crit_eye_skill_keys() {
    static const std::vector<std::string> KEYS = {"xbow_ranger4_crit", "ranger4_crit"};
    return KEYS;
}
// 回傳的是「等級」（0~10；MAPLE_SKILLS裡這兩個技能的values就是{1,2,...,10}，跟maple_buff_value同一個數字，
// 這樣team_skill_max_locked取隊伍最高時才會拿到正確的等級，不需要另外換算單位）
static double maple_crit_eye_own_value(const MapleCharacter& c) {
    double best = 0.0;
    for (auto& k : maple_crit_eye_skill_keys()) best = std::max(best, maple_buff_value(c, k));
    return best;
}
// 魔力強化：每級讓「魔力爪」的技能係數本身 +10 個百分點（滿級230%+100%=330%），只在目前選用魔力爪時生效
// crit_eye_override：首領突襲戰／野外首領團隊用，隊伍裡（含假人夥伴）會心之眼的最高等級，一般情境不傳就是自己的等級
static double maple_skill_coef_bonus_pct(const MapleCharacter& c, const std::string& skill_key,
                                         double crit_eye_override = -1.0) {
    double bonus = 0.0;
    if (skill_key == "magic_claw") bonus += maple_skill_level(c, "mana_boost_ice") * 10.0;
    // 凝冰結凍（元素魔導士四轉）：自己使用冰屬性技能（魔力爪／冰雷合擊）時，技能係數額外+10%/級
    if (skill_key == "magic_claw" || skill_key == "il_wizard_combo")
        bonus += maple_skill_level(c, "il_wizard4_freeze") * 10.0;
    // 淬毒（蝮蛇四轉）：致命暗殺技能係數額外+1~10%/級
    if (skill_key == "dagger_kid4_fatal")
        bonus += maple_skill_level(c, "dagger_kid4_toxin") * 1.0;
    double crit_eye = maple_crit_eye_own_value(c);
    if (crit_eye_override > crit_eye) crit_eye = crit_eye_override;
    bonus += crit_eye * 6.0; // 會心之眼：技能係數+6%/級，滿級+60%
    return bonus;
}
// 二轉／三轉職業技能對「攻擊力」的固定加成（魔力強化／天使祝福／續能激發／鬥氣集中／激勵）
// angel_override／encourage_override：首領突襲戰用，隊伍裡天使祝福／激勵的最高等級（比自己高才會生效），一般情境不傳就是自己的等級
static int64_t maple_job_flat_atk_bonus(const MapleCharacter& c, double angel_override = -1.0, double encourage_override = -1.0) {
    double angel = maple_buff_value(c, "angel_blessing");
    if (angel_override > angel) angel = angel_override;
    double encourage = maple_buff_value(c, "crusader_encourage");
    if (encourage_override > encourage) encourage = encourage_override;
    return (int64_t)(maple_buff_value(c, "mana_boost_ice")
                    + angel
                    + maple_buff_value(c, "energy_boost")
                    + maple_buff_value(c, "crusader_focus")
                    + encourage * 0.5); // 激勵：每2點技能點 +1 攻擊力
}
// 單一部位目前裝備的攻擊力（底子 atk_bonus ＋ 強化卷軸 add_atk ＋ 潛能「攻擊力+」），不含攻擊力%類加成
static int maple_slot_eff_atk(const MapleCharacter& c, const std::string& slot_key) {
    int total = 0;
    if (auto* it = maple_find_item(maple_equipped_key(c, slot_key))) total += it->atk_bonus;
    if (const MapleEnhItem* e = maple_equipped_enh(c, slot_key)) {
        total += e->add_atk;
        total += (int)maple_pot_line_value(e, POT_ATK_FLAT);
    }
    return total;
}
// 盾防精通（騎士線，聖騎士）：副武器是盾牌時，額外把副武器攻擊力的一部分（每級+10%，滿級50%）算進主要輸出，floor取整
static int maple_shield_mastery_extra_atk(const MapleCharacter& c) {
    int lvl = maple_skill_level(c, "knight4_shield_mastery");
    if (lvl <= 0) return 0;
    if (maple_equipped_key(c, "offhand").rfind("oh_shield", 0) != 0) return 0;
    return (int)(maple_slot_eff_atk(c, "offhand") * lvl * 10.0 / 100.0);
}
// 顯示用的裝備攻擊力：所有部位裝備攻擊力加總（含卷軸、潛能「攻擊力+」）× (1 + 潛能「攻擊力%」)；不含任何技能加成
static int maple_effective_equip_atk(const MapleCharacter& c) {
    int total = maple_total_atk(c);
    double pct = maple_pot_total(c, POT_ATK_PCT);
    return pct > 0 ? (int)std::ceil(total * (1.0 + pct / 100.0)) : total;
}
// 戰鬥用的武器攻擊力（乘區）：裝備攻擊力 × (1 + 潛能攻擊力% + 章魚炮台%) ＋ 陣營/飄雪結晶 ＋ 技能固定攻擊力，
// 算完再乘上屬性係數與技能係數。技能的「+攻擊力」都在這裡，不是加在終傷。
static int64_t maple_combat_wpn_atk(const MapleCharacter& c, double angel_override, double encourage_override, int extra_wpn_atk) {
    double pct = maple_pot_total(c, POT_ATK_PCT)
               + maple_buff_value(c, "octopus_turret"); // 章魚炮台：武器攻擊力 +X%
    int total = maple_total_atk(c);
    int64_t equip = pct > 0 ? (int64_t)std::ceil(total * (1.0 + pct / 100.0)) : total;
    return equip + extra_wpn_atk + maple_shield_mastery_extra_atk(c)
         + maple_job_flat_atk_bonus(c, angel_override, encourage_override);
}

// 電閃雷鳴：滿5級後，「冰雷合擊」這招額外多打一次（hits×2）；只認冰雷合擊，改用魔力爪就沒有這個加成
static int maple_effective_hits(const MapleCharacter& c, const MapleSkillDef& sd) {
    if (sd.key == "il_wizard_combo" && maple_skill_maxed(c, "il_wizard_thunder")) return sd.hits * 2;
    // 雷針：1~5級打2下，6~10級打3下
    if (sd.key == "il_wizard4_lightning_needle") {
        int lvl = maple_skill_level(c, sd.key);
        return lvl >= 6 ? 3 : 2;
    }
    return sd.hits;
}
// 主屬性係數（武器係數）：職業本身的係數 ＋ 身上裝備的額外加成（例如竹刀 +1.0）
static double maple_primary_coef(const MapleCharacter& c) {
    double coef = maple_job_of(c).primary_coef;
    for (auto& slot : MAPLE_SLOTS)
        if (const MapleItemDef* it = maple_find_item(maple_equipped_key(c, slot.key))) coef += it->primary_coef_bonus;
    return coef;
}
// 顯示用（養成主畫面的「攻擊力 X~Y」）：只算基礎公式 (主屬性*武器係數+副屬性*副屬性係數)×裝備攻擊力，
// 不疊加技能係數、也不疊加二轉職業的固定/百分比/倍率加成——那些只在實際戰鬥（冒險/野王/突襲）的傷害
// 計算裡才套用，見下面 maple_atk_power_max/min。
static int64_t maple_atk_power_base_max(const MapleCharacter& c) {
    const MapleJobDef& j = maple_job_of(c);
    double primary   = maple_stat_value(c, j.primary_stat);
    double secondary = maple_stat_value(c, j.secondary_stat);
    return (int64_t)std::ceil((maple_primary_coef(c) * primary + j.secondary_coef * secondary) * maple_effective_equip_atk(c) / 100.0);
}
static int64_t maple_atk_power_base_min(const MapleCharacter& c) {
    const MapleJobDef& j = maple_job_of(c);
    double primary   = maple_stat_value(c, j.primary_stat);
    double secondary = maple_stat_value(c, j.secondary_stat);
    double mastery = maple_eff_weapon_mastery(c);
    return (int64_t)std::ceil((maple_primary_coef(c) * 0.9 * mastery * primary + j.secondary_coef * secondary) * maple_effective_equip_atk(c) / 100.0);
}

// 戰鬥基礎攻擊力（技能係數套用之前那一步），給「閃。索命」這種不是取代主攻擊技能、而是額外多打一下的被動用，
// 跟 maple_atk_power_max/min 開頭那段公式完全一樣，獨立拆出來是因為那兩個函式裡面那段沒有單獨給外部呼叫
static int64_t maple_combat_base_atk_max(const MapleCharacter& c, double angel_override, int extra_wpn_atk, double encourage_override) {
    const MapleJobDef& j = maple_job_of(c);
    double primary   = maple_stat_value(c, j.primary_stat);
    double secondary = maple_stat_value(c, j.secondary_stat);
    return (int64_t)std::ceil((maple_primary_coef(c) * primary + j.secondary_coef * secondary)
                              * maple_combat_wpn_atk(c, angel_override, encourage_override, extra_wpn_atk) / 100.0);
}
static int64_t maple_combat_base_atk_min(const MapleCharacter& c, double angel_override, int extra_wpn_atk, double encourage_override) {
    const MapleJobDef& j = maple_job_of(c);
    double primary   = maple_stat_value(c, j.primary_stat);
    double secondary = maple_stat_value(c, j.secondary_stat);
    double mastery = maple_eff_weapon_mastery(c);
    return (int64_t)std::ceil((maple_primary_coef(c) * 0.9 * mastery * primary + j.secondary_coef * secondary)
                              * maple_combat_wpn_atk(c, angel_override, encourage_override, extra_wpn_atk) / 100.0);
}
// 閃。索命（四轉，遊俠線）：boss限定，不是取代主攻擊技能，是「像攻擊技能一樣」額外多打一下——
// 用自己的係數（20~100%）乘基礎攻擊力，每次攻擊固定只追加一下（不隨主技能的下數增加）；不吃會心之眼（那是加在「主攻擊技能」係數上的），
// 但吃 maple_job_dmg_pct_bonus（跟主傷害共用同一套總傷害%加成），回傳的是「額外加上去的傷害」，呼叫端自己加進 min/max_dmg
static void maple_deathmark_extra_dmg(const MapleCharacter& c, double angel_override, int extra_wpn_atk,
                                      double encourage_override, double& extra_min, double& extra_max) {
    extra_min = extra_max = 0.0;
    int lvl = maple_skill_level(c, "ranger4_deathmark");
    if (lvl <= 0) return;
    const MapleSkillDef* dm = maple_find_skill("ranger4_deathmark");
    if (!dm || lvl > (int)dm->values.size()) return;
    double coef = dm->values[lvl - 1];
    double pct_bonus = 1.0 + maple_job_dmg_pct_bonus(c);
    extra_max = maple_combat_base_atk_max(c, angel_override, extra_wpn_atk, encourage_override) * coef / 100.0 * pct_bonus;
    extra_min = maple_combat_base_atk_min(c, angel_override, extra_wpn_atk, encourage_override) * coef / 100.0 * pct_bonus;
}
// 毒雨（四轉，蝮蛇線）：自己造成的毒屬性傷害額外 ×1.02~1.10，轉成等效的加法%
static double maple_rain_bonus_pct(const MapleCharacter& c) {
    double v = maple_buff_value(c, "dagger_kid4_rain");
    return v > 0 ? (v - 1.0) * 100.0 : 0.0;
}
// 蝮蛇專屬：目前「主攻擊技能」算不算毒屬性（淬毒生效中的致命暗殺才算，落葉斬／沒點淬毒的致命暗殺都不算）
static bool maple_viper_main_atk_is_poison(const MapleCharacter& c) {
    return c.adv_atk_skill == "dagger_kid4_fatal" && maple_skill_level(c, "dagger_kid4_toxin") > 0;
}
// 蝮蛇專屬：毒屬性傷害的加成%——毒藥瓶+5%、毒雨自己+2~10%、目標被毒雨變成弱毒再+50%，三者加算、不是相乘
// （target_weak：冒險沒有隊伍概念，傳自己的毒雨投資；打王/突襲傳隊伍最高，見呼叫端）
static double maple_viper_poison_mult_pct(const MapleCharacter& c, bool target_weak) {
    double pct = 0.0;
    if (maple_equipped_key(c, "offhand") == "oh_poison_vial_120") pct += 5.0; // 毒藥瓶
    pct += maple_rain_bonus_pct(c); // 毒雨：自己造成的額外%
    if (target_weak) pct += 50.0;  // 毒雨：目標被變成弱毒
    return pct;
}
// 飛毒殺／飛毒殺+（四轉，夜使者線／蝮蛇線／暗夜行者線）：跟閃。索命同一種「額外一下」寫法，但不限首領戰，冒險/打王都有效；
// 用自己的係數乘基礎攻擊力，每次攻擊固定只追加一下（不隨主技能的下數增加）；不吃會心之眼。
// 飛毒殺+是毒屬性，額外吃毒藥瓶/毒雨加成，飛毒殺(夜使者/暗夜行者)不吃
static void maple_poison_extra_dmg(const MapleCharacter& c, double angel_override, int extra_wpn_atk,
                                    double encourage_override, bool target_weak, double& extra_min, double& extra_max) {
    extra_min = extra_max = 0.0;
    std::string key = "dart_kid4_poison";
    int lvl = maple_skill_level(c, key);
    if (lvl <= 0) { key = "dagger_kid4_poisonplus"; lvl = maple_skill_level(c, key); }
    if (lvl <= 0) { key = "dagger_kid4_sword_poison"; lvl = maple_skill_level(c, key); }
    if (lvl <= 0) return;
    const MapleSkillDef* sd = maple_find_skill(key);
    if (!sd || lvl > (int)sd->values.size()) return;
    double coef = sd->values[lvl - 1];
    double pct_bonus = 1.0 + maple_job_dmg_pct_bonus(c);
    if (key == "dagger_kid4_poisonplus") pct_bonus *= (1.0 + maple_viper_poison_mult_pct(c, target_weak) / 100.0);
    extra_max = maple_combat_base_atk_max(c, angel_override, extra_wpn_atk, encourage_override) * coef / 100.0 * pct_bonus;
    extra_min = maple_combat_base_atk_min(c, angel_override, extra_wpn_atk, encourage_override) * coef / 100.0 * pct_bonus;
}
// 補刀（暗夜行者四轉）：致命暗殺結束後，額外一擊「不吃爆擊傷害」的痛擊(110~200%)，只有一下（不隨主技能下數增加）。
// 呼叫端算完min/max_dmg後還會統一乘上(1+crit_p)的期望值，這裡先把這一下除以(1+crit_p)中和掉，
// 這樣加總完再被乘一次(1+crit_p)，剛好還原成不吃爆擊加成的原始數值
static void maple_followup_extra_dmg(const MapleCharacter& c, double angel_override, int extra_wpn_atk,
                                      double encourage_override, double crit_p, double& extra_min, double& extra_max) {
    extra_min = extra_max = 0.0;
    if (c.adv_atk_skill != "dagger_kid4_sword_fatal") return;
    int lvl = maple_skill_level(c, "dagger_kid4_sword_followup");
    if (lvl <= 0) return;
    const MapleSkillDef* sd = maple_find_skill("dagger_kid4_sword_followup");
    if (!sd || lvl > (int)sd->values.size()) return;
    double coef = sd->values[lvl - 1];
    double pct_bonus = 1.0 + maple_job_dmg_pct_bonus(c);
    double denom = std::max(1e-6, 1.0 + crit_p);
    extra_max = maple_combat_base_atk_max(c, angel_override, extra_wpn_atk, encourage_override) * coef / 100.0 * pct_bonus / denom;
    extra_min = maple_combat_base_atk_min(c, angel_override, extra_wpn_atk, encourage_override) * coef / 100.0 * pct_bonus / denom;
}

// 戰鬥用（冒險/野王/突襲傷害計算）：攻擊力是一個範圍：最大＝主屬性係數全開；
// 最小＝主屬性係數只算 0.9*熟練度（基礎10%，武器精通每級+5%）。兩者最後都要 /100。
// 若玩家選擇了攻擊技能：damage_coef 套用技能係數取代基礎100%；
// damage_fixed 直接固定傷害（不吃屬性，最大最小相同）。算完後再疊加二轉職業技能的固定/百分比/倍率加成。
// extra_wpn_atk：額外的武器攻擊力（陣營攻擊力，只有冒險會傳），跟裝備攻擊力一起乘上屬性係數
static int64_t maple_atk_power_max(const MapleCharacter& c, double angel_override = -1.0, int extra_wpn_atk = 0,
                                   double encourage_override = -1.0, double crit_eye_override = -1.0) {
    const MapleJobDef& j = maple_job_of(c);
    double primary   = maple_stat_value(c, j.primary_stat);
    double secondary = maple_stat_value(c, j.secondary_stat);
    int64_t base = (int64_t)std::ceil((maple_primary_coef(c) * primary + j.secondary_coef * secondary)
                                      * maple_combat_wpn_atk(c, angel_override, encourage_override, extra_wpn_atk) / 100.0);
    int64_t result;
    const MapleSkillDef* sd = maple_current_atk_skill(c);
    if (!sd) result = base;
    else {
        int lvl = maple_skill_level(c, sd->key);
        double coef = sd->values[lvl-1] + maple_skill_coef_bonus_pct(c, sd->key, crit_eye_override);
        int hits = maple_effective_hits(c, *sd);
        result = (sd->type == "damage_fixed") ? (int64_t)sd->values[lvl-1] * hits
                                               : (int64_t)std::ceil(base * coef / 100.0 * hits);
    }
    result = (int64_t)std::ceil(result * (1.0 + maple_job_dmg_pct_bonus(c)));
    return result;
}
static int64_t maple_atk_power_min(const MapleCharacter& c, double angel_override = -1.0, int extra_wpn_atk = 0,
                                   double encourage_override = -1.0, double crit_eye_override = -1.0) {
    const MapleJobDef& j = maple_job_of(c);
    double primary   = maple_stat_value(c, j.primary_stat);
    double secondary = maple_stat_value(c, j.secondary_stat);
    double mastery = maple_eff_weapon_mastery(c);
    int64_t base = (int64_t)std::ceil((maple_primary_coef(c) * 0.9 * mastery * primary + j.secondary_coef * secondary)
                                      * maple_combat_wpn_atk(c, angel_override, encourage_override, extra_wpn_atk) / 100.0);
    int64_t result;
    const MapleSkillDef* sd = maple_current_atk_skill(c);
    if (!sd) result = base;
    else {
        int lvl = maple_skill_level(c, sd->key);
        double coef = sd->values[lvl-1] + maple_skill_coef_bonus_pct(c, sd->key, crit_eye_override);
        int hits = maple_effective_hits(c, *sd);
        result = (sd->type == "damage_fixed") ? (int64_t)sd->values[lvl-1] * hits
                                               : (int64_t)std::ceil(base * coef / 100.0 * hits);
    }
    result = (int64_t)std::ceil(result * (1.0 + maple_job_dmg_pct_bonus(c)));
    return result;
}
static double maple_atk_power_avg(const MapleCharacter& c, double angel_override = -1.0, int extra_wpn_atk = 0,
                                  double encourage_override = -1.0, double crit_eye_override = -1.0) {
    return (maple_atk_power_min(c, angel_override, extra_wpn_atk, encourage_override, crit_eye_override)
          + maple_atk_power_max(c, angel_override, extra_wpn_atk, encourage_override, crit_eye_override)) / 2.0;
}

// ─── 卷軸商店 ───────────────────────────────────────────────────────────────
// MapleScrollDef／MAPLE_SCROLLS 資料表搬到 maple_items.h 了，這裡只留邏輯。

static const MapleScrollDef* maple_find_scroll(const std::string& key) {
    for (auto& s : MAPLE_SCROLLS) if (s.key == key) return &s;
    return nullptr;
}
static const MapleScrollDef* maple_find_scroll_by_id(int id) {
    if (!id) return nullptr;
    for (auto& s : MAPLE_SCROLLS) if (s.item_id == id) return &s;
    return nullptr;
}
// 賣出卷軸的單價：依成功率（越低越稀有）落在 1000~4000 之間
static int64_t maple_scroll_sell_price(const MapleScrollDef& s) {
    if (s.rate >= 100) return 1000;
    if (s.rate >= 60)  return 2000;
    if (s.rate >= 50)  return 2500;
    return 4000;
}

static std::string maple_scroll_effect_text(const MapleScrollDef& s) {
    if (s.is_flame_orb) return "力量／敏捷／智力／幸運四個屬性各自隨機 +6 ~ -2（只能用在殘暴炎魔頭盔／混沌炎魔頭盔，會消耗 1 次卷軸使用次數，結果累加在裝備上）。";
    if (s.is_curse_shield) return "套用在任何裝備上，讓它進入「保護」狀態：只保護下一張卷軸，那張若爆炸會被擋下來（裝備不會消失）；不管那張結果如何，保護都會失效。";
    if (s.restore_slot) return "歸還1次已使用的卷軸次數（只能用在已有強化失敗紀錄的裝備）。"
        + std::string(s.explode_pct > 0 ? "⚠️失敗必爆炸，裝備直接消失！" : "失敗不會損壞裝備，只是卷軸白用掉。");
    std::string t;
    if (s.atk_bonus       > 0) t += (t.empty() ? "" : "、") + std::string("攻擊力+") + std::to_string(s.atk_bonus);
    if (s.primary_bonus   > 0) t += (t.empty() ? "" : "、") + std::string("主屬性+") + std::to_string(s.primary_bonus);
    if (s.secondary_bonus > 0) t += (t.empty() ? "" : "、") + std::string("副屬性+") + std::to_string(s.secondary_bonus);
    if (s.str_bonus > 0 && s.str_bonus == s.dex_bonus && s.dex_bonus == s.int_bonus && s.int_bonus == s.luk_bonus)
        t += (t.empty() ? "" : "、") + std::string("全屬性+") + std::to_string(s.str_bonus);
    else {
        if (s.str_bonus > 0) t += (t.empty() ? "" : "、") + std::string("力量+") + std::to_string(s.str_bonus);
        if (s.dex_bonus > 0) t += (t.empty() ? "" : "、") + std::string("敏捷+") + std::to_string(s.dex_bonus);
        if (s.int_bonus > 0) t += (t.empty() ? "" : "、") + std::string("智力+") + std::to_string(s.int_bonus);
        if (s.luk_bonus > 0) t += (t.empty() ? "" : "、") + std::string("幸運+") + std::to_string(s.luk_bonus);
    }
    return t;
}

// 某卷軸能否用在某部位（依 applies_to 文字比對；武器部位用當前武器類型）
static bool maple_scroll_applies(const MapleScrollDef& s, const MapleCharacter& c, const std::string& slot) {
    if (s.is_curse_shield) return true; // 詛咒保護卷：不分部位，任何裝備都能用
    if (s.is_flame_orb) { // 炎珠：只有目前穿著殘暴炎魔頭盔／混沌炎魔頭盔才能用
        if (slot != "helmet") return false;
        std::string hk = maple_equipped_key(c, slot);
        return hk == "arm_flame_demon_helmet" || hk == "arm_chaos_flame_demon_helmet";
    }
    if (slot == "weapon") {
        std::string wt = maple_weapon_type(c);
        return !wt.empty() && s.applies_to.find(wt) != std::string::npos;
    }
    std::string cn;
    if      (slot == "earring")  cn = "耳環";
    else if (slot == "ring" || slot == "ring2") cn = "戒指";
    else if (slot == "necklace") cn = "項鍊";
    else if (slot == "helmet")   cn = "頭盔";
    else if (slot == "glove")    cn = "手套";
    else if (slot == "clothes")  cn = "套服";
    else if (slot == "shoes")    cn = "鞋子";
    return !cn.empty() && s.applies_to.find(cn) != std::string::npos;
}

// 某部位的卷軸使用次數上限（武器 7、戒指/項鍊 3、其餘 5；少數道具有個別覆寫，見 item_key）
static int maple_enh_max_slots(const std::string& slot, const std::string& item_key = "") {
    // 芽孢系列特例：鞋子／四種芽孢武器強化上限都是10次
    static const std::set<std::string> SPORE_10_SLOT = {
        "arm_spore_shoes", "wpn_spore_sword", "wpn_spore_sniper", "wpn_spore_rifle", "wpn_spore_staff"
    };
    if (SPORE_10_SLOT.count(item_key)) return 10;
    if (item_key == "arm_sauna_robe") return 10; // 桑拿服（咕咕鐘掉落）：可強化10次
    if (item_key == "arm_flame_demon_helmet") return 10; // 殘暴炎魔頭盔（殘暴炎魔掉落）：可強化10次
    if (item_key == "arm_chaos_flame_demon_helmet") return 10; // 混沌炎魔頭盔（殘暴炎魔 0.1% 掉落）：可強化10次
    if (slot == "weapon") return 7;
    if (slot == "ring" || slot == "ring2" || slot == "necklace") return 3;
    return 5;
}
// 顯示用：✨成功次數 ＋（強化 已用次數/上限）＋ 保護狀態圖示，slot 決定上限是武器(7)還是其他(5)
static std::string maple_enh_badge(const MapleEnhItem& e, const std::string& slot) {
    return " ✨+" + std::to_string(e.enh_count)
         + "（強化 " + std::to_string(e.slots_used) + "/" + std::to_string(maple_enh_max_slots(slot, e.base_key)) + "）"
         + (e.curse_shield ? " 🛡️" : "");
}

// 對某部位「目前裝備的那件」使用一張卷軸。回傳結果訊息；ok 表示是否有實際消耗卷軸。
// 呼叫前必須持有 data_mutex。
static std::string maple_enh_apply(MapleCharacter& c, const std::string& slot,
                                   const std::string& scroll_key, bool& ok) {
    ok = false;
    const MapleScrollDef* s = maple_find_scroll(scroll_key);
    if (!s) return "找不到這張卷軸。";
    std::string base = maple_equipped_key(c, slot);
    if (base.empty() || base == "wooden_sword") return "這個部位沒有可強化的裝備。";
    if (!maple_scroll_applies(*s, c, slot))     return "這張卷軸不能用在這個部位。";
    auto sit = c.scrolls.find(scroll_key);
    if (sit == c.scrolls.end() || sit->second <= 0) return "你沒有這張卷軸。";

    int max_slots = maple_enh_max_slots(slot, base);
    std::string raw = maple_equipped_raw(c, slot);

    // 詛咒保護卷：可用在任何裝備上，不佔用強化次數上限，套用後裝備進入「保護」狀態，
    // 下一次本該因詛咒卷爆炸時會被擋下來（見下方兩處 boom 判定），保護用掉後失效。
    if (s->is_curse_shield) {
        MapleEnhItem* pe = maple_eq_is_enh(raw) ? maple_find_enh(c, maple_eq_enh_id(raw)) : nullptr;
        if (pe && pe->curse_shield) return "這件裝備已經有保護狀態了，不需要重複套用。";
        sit->second--;
        if (sit->second <= 0) c.scrolls.erase(sit);
        ok = true;
        if (!pe) {
            MapleEnhItem ne;
            ne.id = c.enh_next_id++;
            ne.base_key = base;
            c.enh_items.push_back(ne);
            pe = &c.enh_items.back();
            maple_set_equipped(c, slot, "#" + std::to_string(ne.id));
        }
        pe->curse_shield = true;
        return "🛡️ 已套用保護狀態！只保護下一張卷軸：那張若爆炸，裝備不會消失；不管結果如何，用完一張保護就失效。";
    }

    // 純白／潔白卷軸：只能用在已經有強化失敗紀錄的裝備上，不佔用強化次數上限，
    // 成功歸還1次已使用的卷軸次數；失敗會不會爆炸看 explode_pct——
    // 純白沒有「純失敗」的中間結果（explode_pct = 100-成功率，失敗必爆），潔白則 explode_pct=0，失敗只是卷軸白用掉。
    if (s->restore_slot) {
        if (!maple_eq_is_enh(raw)) return "這件裝備沒有強化失敗紀錄，不能使用這張卷軸。";
        MapleEnhItem* e = maple_find_enh(c, maple_eq_enh_id(raw));
        if (!e) return "強化實例遺失，請重試。";
        if (e->slots_used <= e->enh_count) return "這件裝備沒有強化失敗紀錄，不能使用這張卷軸。";
        sit->second--;
        if (sit->second <= 0) c.scrolls.erase(sit);
        ok = true;
        static std::mt19937 white_rng(std::random_device{}());
        int roll = std::uniform_int_distribution<int>(0, 99)(white_rng);
        bool success = roll < s->rate;
        bool boom    = !success && s->explode_pct > 0 && roll < s->rate + s->explode_pct;
        // 保護只保護「下一張」卷軸：不管這張結果如何，保護都會用掉
        bool had_shield = e->curse_shield;
        e->curse_shield = false;
        bool shielded = false;
        if (boom && had_shield) { boom = false; shielded = true; }
        std::string shield_note = had_shield && !shielded ? "\n🛡️ 保護狀態已用掉（這次沒有爆炸）" : "";
        if (success) {
            e->slots_used--;
            return "✨ 卷軸成功！已歸還 1 次可用卷軸次數，目前已使用 "
                 + std::to_string(e->slots_used) + "/" + std::to_string(max_slots) + " 次。" + shield_note;
        }
        if (boom) {
            int eid = e->id;
            maple_set_equipped(c, slot, "");
            c.enh_items.erase(std::remove_if(c.enh_items.begin(), c.enh_items.end(),
                                              [&](const MapleEnhItem& x){ return x.id == eid; }), c.enh_items.end());
            return "💥💥 卷軸失敗，裝備直接爆炸消失了！這個部位現在是空的。";
        }
        std::string msg = "💥 卷軸失敗！卷軸已消耗（裝備沒有損壞，次數沒有歸還）。" + shield_note;
        if (shielded) msg += "\n🛡️ 保護狀態發動，擋下了這次爆炸！（保護已用掉）";
        return msg;
    }

    // 取得（必要時建立）此部位的強化實例
    MapleEnhItem* e = nullptr;
    if (maple_eq_is_enh(raw)) {
        e = maple_find_enh(c, maple_eq_enh_id(raw));
        if (e && e->slots_used >= max_slots)
            return "🚫 這件裝備的強化次數已用完（上限 " + std::to_string(max_slots) + " 次）。";
    } else {
        // 把目前「穿在身上」這件純裝備升級成強化實例。
        // 注意：這裡不能去扣 c.equipment[base]——穿在身上的這件早在裝備當下就已經從背包扣掉了，
        // c.equipment[base] 這時候如果有數量，代表的是「另外的備用品」，不是這件正在被強化的本體，
        // 扣它會誤刪玩家的備用裝備（同一件武器穿一把、包包裡還放一把沒強化的情況就會踩到）。
        MapleEnhItem ne;
        ne.id = c.enh_next_id++;
        ne.base_key = base;
        c.enh_items.push_back(ne);
        e = &c.enh_items.back();
        maple_set_equipped(c, slot, "#" + std::to_string(ne.id));
    }
    if (!e) return "強化實例遺失，請重試。";

    // 消耗卷軸並擲骰
    sit->second--;
    if (sit->second <= 0) c.scrolls.erase(sit);
    e->slots_used++;
    ok = true;

    int left = max_slots - e->slots_used;
    static std::mt19937 enh_rng(std::random_device{}());
    int roll = std::uniform_int_distribution<int>(0, 99)(enh_rng);
    bool success = roll < s->rate;
    bool boom    = !success && s->explode_pct > 0 && roll < s->rate + s->explode_pct;
    // 保護只保護「下一張」卷軸：不管這張結果如何，保護都會用掉
    bool had_shield = e->curse_shield;
    e->curse_shield = false;
    bool shielded = false;
    if (boom && had_shield) { boom = false; shielded = true; }
    std::string shield_note = had_shield && !shielded ? "\n🛡️ 保護狀態已用掉（這次沒有爆炸）" : "";
    if (boom) {
        // 詛咒卷軸爆炸：裝備直接消失（連同已疊加的強化效果一起沒了），這個部位變回空的
        int eid = e->id;
        maple_set_equipped(c, slot, "");
        c.enh_items.erase(std::remove_if(c.enh_items.begin(), c.enh_items.end(),
                                          [&](const MapleEnhItem& x){ return x.id == eid; }), c.enh_items.end());
        return "💥💥 詛咒發動，裝備直接爆炸消失了！這個部位現在是空的。";
    }
    if (!success) {
        std::string msg = "💥 強化失敗！卷軸已消耗（裝備沒有損壞）。剩餘次數：" + std::to_string(left) + shield_note;
        if (shielded) msg += "\n🛡️ 保護狀態發動，擋下了這次爆炸！（保護已用掉）";
        return msg;
    }
    if (s->is_flame_orb) { // 四個屬性各自隨機 -2~+6，累加在這件裝備上（次數已在上面扣掉）
        static std::mt19937 flame_rng(std::random_device{}());
        std::uniform_int_distribution<int> d(-2, 6);
        int ds = d(flame_rng), dd = d(flame_rng), di = d(flame_rng), dl = d(flame_rng);
        e->add_str += ds; e->add_dex += dd; e->add_int += di; e->add_luk += dl;
        e->enh_count++;
        return "🔥 炎珠發動！力量" + maple_signed(ds) + "、敏捷" + maple_signed(dd) + "、智力" + maple_signed(di)
             + "、幸運" + maple_signed(dl) + "　剩餘次數：" + std::to_string(left) + shield_note;
    }
    e->add_primary   += s->primary_bonus;
    e->add_secondary += s->secondary_bonus;
    e->add_atk       += s->atk_bonus;
    e->add_str       += s->str_bonus;
    e->add_dex       += s->dex_bonus;
    e->add_int       += s->int_bonus;
    e->add_luk       += s->luk_bonus;
    e->enh_count++;
    return "✨ 強化成功！" + maple_scroll_effect_text(*s) + "　剩餘次數：" + std::to_string(left) + shield_note;
}

// ─── 潛能 ───────────────────────────────────────────────────────────────────
// 目前只開放副武器。品質分4階：0普通/1稀有/2史詩/3傳說，洗的時候有機率從目前品質再往上一階
// （普通→稀有8%、稀有→史詩4%、史詩→傳說2%，傳說是頂），品質決定重骰時每一行詞條各自的「行品質」分布，
// 行品質再決定這一行能骰到哪些詞條種類、數值多少。可以鎖詞條避免被洗掉，鎖得越多洗一次越貴。
static const std::set<std::string> MAPLE_POTENTIAL_SLOTS = {"offhand", "helmet"}; // 目前開放洗潛能的部位，之後開放其他部位往這裡加
// 頭盔：只有限制等級 70 以上的頭盔才能洗，而且洗不到攻擊力%／攻擊力／BOSS傷害／攻擊間隔（最好的詞條是屬性%）
static const int MAPLE_HELMET_POT_MIN_LEVEL = 70;
static bool maple_pot_type_allowed(const std::string& slot, int type) {
    if (slot == "helmet")
        return type != POT_ATK_PCT && type != POT_ATK_FLAT && type != POT_BOSS_DMG && type != POT_ATK_SPEED;
    return true;
}

// 骰某一行的「行品質」：依裝備目前的潛能總品質決定分布（見使用者指定的四組機率表）
static int maple_pot_roll_line_grade(int item_grade, std::mt19937& rng) {
    int roll = std::uniform_int_distribution<int>(1, 100)(rng);
    if (item_grade <= 0) return 0;                                   // 普通：100%普通
    if (item_grade == 1) return roll <= 65 ? 0 : 1;                  // 稀有：65普通/35稀有
    if (item_grade == 2) { if (roll <= 45) return 0; if (roll <= 85) return 1; return 2; } // 史詩：45/40/15
    if (roll <= 30) return 0; if (roll <= 70) return 1; if (roll <= 90) return 2; return 3; // 傳說：30/40/20/10
}
// 某詞條種類在某「行品質」下的數值：每種詞條都是依行品質（普通/稀有/史詩/傳說）的固定階梯值
static double maple_pot_roll_value(int type, int line_grade, std::mt19937& /*rng*/) {
    switch (type) {
        case POT_ATK_PCT:       { static const int v[4] = {0, 1, 2, 3};     return v[line_grade]; }
        case POT_RANDSTAT_PCT:  { static const int v[4] = {0, 1, 2, 3};     return v[line_grade]; }
        case POT_BOSS_DMG:      { static const int v[4] = {2, 3, 4, 5};     return v[line_grade]; }
        case POT_ATK_FLAT:      { static const int v[4] = {2, 3, 4, 5};     return v[line_grade]; }
        case POT_RANDSTAT_FLAT: { static const int v[4] = {10, 20, 30, 40}; return v[line_grade]; }
        case POT_REST_SEC:      { static const int v[4] = {1, 2, 3, 4};     return v[line_grade]; }
        case POT_ATK_SPEED:     { static const int v[4] = {0, 0, 1, 2};     return v[line_grade]; }
        case POT_COIN_PCT:      { static const int v[4] = {2, 3, 4, 5};     return v[line_grade]; }
        case POT_EXP_PCT:       { static const int v[4] = {2, 3, 4, 5};     return v[line_grade]; }
    }
    return 0;
}
// 重骰單一（未鎖定的）行：先骰行品質，再從該行品質能骰到的詞條種類裡均勻選一種，最後骰數值
static void maple_pot_roll_line(int item_grade, std::mt19937& rng, int& type, double& value, int& sub,
                                const std::string& slot = "offhand") {
    int line_grade = maple_pot_roll_line_grade(item_grade, rng);
    std::vector<int> eligible;
    for (int t = 0; t < POT_TYPE_COUNT; t++)
        if (MAPLE_POT_TYPES[t].min_grade <= line_grade && maple_pot_type_allowed(slot, t)) eligible.push_back(t);
    type = eligible[std::uniform_int_distribution<int>(0, (int)eligible.size() - 1)(rng)];
    value = maple_pot_roll_value(type, line_grade, rng);
    sub = (type == POT_RANDSTAT_PCT || type == POT_RANDSTAT_FLAT)
        ? std::uniform_int_distribution<int>(0, 3)(rng) : 0; // 力/敏/智/幸四選一
}
// 洗一次的瘋幣花費：依鎖定行數（0/1/2 行）
static int64_t maple_pot_coin_cost(int locked_count) {
    if (locked_count >= 2) return 1000000;
    if (locked_count == 1) return 100000;
    return 10000;
}
// 這個強化實例目前鎖定了幾行
static int maple_pot_locked_count(const MapleEnhItem& e) {
    return (e.pot1_locked ? 1 : 0) + (e.pot2_locked ? 1 : 0) + (e.pot3_locked ? 1 : 0);
}
// 潛能洗裝：消耗 1 顆潛能方塊＋瘋幣（視鎖定行數 1萬/10萬/100萬），有機率提升裝備的潛能總品質，
// 重骰所有「未鎖定」的行（鎖定的行維持原樣）。呼叫前必須持有 data_mutex。
// adv=true：改用「高級潛能方塊」——品質低於史詩直接升到史詩、史詩有 5% 升傳說（一般方塊 2%），然後洗一次潛能；瘋幣花費一樣
static std::string maple_potential_reroll(MapleCharacter& c, const std::string& slot, bool& ok, bool adv = false) {
    const std::string cube_key = adv ? "potential_cube_adv" : "potential_cube";
    ok = false;
    if (!MAPLE_POTENTIAL_SLOTS.count(slot)) return "這個部位目前還不開放洗潛能。";
    std::string base = maple_equipped_key(c, slot);
    if (base.empty() || base == "wooden_sword") return "這個部位沒有裝備。";
    if (slot == "helmet") {
        const MapleItemDef* hd = maple_find_item(base);
        if (!hd || hd->level_req < MAPLE_HELMET_POT_MIN_LEVEL)
            return "頭盔要限制等級 " + std::to_string(MAPLE_HELMET_POT_MIN_LEVEL) + " 以上才能洗潛能。";
    }

    MapleEnhItem* e = nullptr;
    std::string raw = maple_equipped_raw(c, slot);
    if (maple_eq_is_enh(raw)) {
        e = maple_find_enh(c, maple_eq_enh_id(raw));
    } else {
        MapleEnhItem ne;
        ne.id = c.enh_next_id++;
        ne.base_key = base;
        c.enh_items.push_back(ne);
        e = &c.enh_items.back();
        maple_set_equipped(c, slot, "#" + std::to_string(ne.id));
    }
    if (!e) return "強化實例遺失，請重試。";

    int locked = maple_pot_locked_count(*e);
    int64_t coin_cost = maple_pot_coin_cost(locked);
    int cube = c.equipment.count(cube_key) ? c.equipment.at(cube_key) : 0;
    if (cube <= 0) return adv ? "你沒有高級潛能方塊。" : "你沒有潛能方塊。";
    if (c.coins < coin_cost) return "瘋幣不足（需要 " + std::to_string(coin_cost) + " 瘋幣）。";

    c.equipment[cube_key]--;
    if (c.equipment[cube_key] <= 0) c.equipment.erase(cube_key);
    c.coins -= coin_cost;
    ok = true;

    static std::mt19937 pot_rng(std::random_device{}());
    static const int UPGRADE_PCT[4] = {8, 4, 2, 0}; // 普通→稀有8%、稀有→史詩4%、史詩→傳說2%、傳說頂了
    bool upgraded = false;
    if (adv) {
        if (e->pot_grade < 2) { e->pot_grade = 2; upgraded = true; } // 高級方塊：直接升到史詩
        else if (e->pot_grade == 2 && std::uniform_int_distribution<int>(1, 100)(pot_rng) <= 5) { e->pot_grade = 3; upgraded = true; } // 史詩→傳說 5%
    } else if (e->pot_grade < 3) {
        int roll = std::uniform_int_distribution<int>(1, 100)(pot_rng);
        if (roll <= UPGRADE_PCT[e->pot_grade]) { e->pot_grade++; upgraded = true; }
    }
    if (!e->pot1_locked) maple_pot_roll_line(e->pot_grade, pot_rng, e->pot1_type, e->pot1_value, e->pot1_sub, slot);
    if (!e->pot2_locked) maple_pot_roll_line(e->pot_grade, pot_rng, e->pot2_type, e->pot2_value, e->pot2_sub, slot);
    if (!e->pot3_locked) maple_pot_roll_line(e->pot_grade, pot_rng, e->pot3_type, e->pot3_value, e->pot3_sub, slot);

    std::string msg = "🔮 潛能已重新洗出！目前品質：**" + std::string(MAPLE_POT_GRADE_NAME[e->pot_grade]) + "**";
    if (upgraded) msg += "（本次升階！）";
    msg += "\n1️⃣ " + maple_pot_line_text(e->pot1_type, e->pot1_value, e->pot1_sub) + (e->pot1_locked ? " 🔒" : "");
    msg += "\n2️⃣ " + maple_pot_line_text(e->pot2_type, e->pot2_value, e->pot2_sub) + (e->pot2_locked ? " 🔒" : "");
    msg += "\n3️⃣ " + maple_pot_line_text(e->pot3_type, e->pot3_value, e->pot3_sub) + (e->pot3_locked ? " 🔒" : "");
    return msg;
}

// ─── 冒險 ───────────────────────────────────────────────────────────────────
// 每隻怪的瘋幣掉落是一個範圍，收益估算與結算都用範圍平均值。

struct MapleAdvMonsterDef { std::string name; int hp; int64_t exp; int coin_min; int coin_max; int def = 0; std::string image_url; };
struct MapleAdvRegionDef {
    std::string key, name;
    int suggested_level;
    bool open; // 是否已經開放
    MapleAdvMonsterDef monster;
    std::vector<std::string> bonus_jobs; // 這些職業在這張圖有攻擊力加成，空＝無（key 對應 MAPLE_JOBS，可以不只一個）
    double      bonus_mult = 1.0; // 符合的職業攻擊力倍率
    double      all_dmg_mult = 1.0; // 所有人在這張圖的傷害倍率（例：0.5＝全員傷害減半）
    std::string long_drop_key;      // 一次冒險滿 long_drop_secs 秒才結算，額外掉落這個道具 ×1（空＝沒有）
    int64_t     long_drop_secs = 0;
    // 技能書掉落：{道具key, 每小時機率%}，結算時依本次冒險時數(含零頭)算機率，依序擲骰，第一個中的就停（一次結算最多掉一本）
    std::vector<std::pair<std::string,double>> book_drops;
};

static const std::vector<MapleAdvRegionDef> MAPLE_ADV_REGIONS = {
    {"archer_range",         "弓箭手訓練場", 1,  true, {"紅寶",     40,   8,  12,  18, 0, "assets/pet/nunbao_red.png"}},
    {"trapdoor",             "小心掉落",     10, true, {"三眼章魚", 200, 24,  24,  36, 0, "assets/adv/trapdoor.png"}},
    {"blue_mushroom_forest", "藍菇菇樹林",   15, true, {"藍菇菇",   350, 32,  36,  54, 0, "assets/pet/gugu_blue.png"}},
    {"ruins_dig_site",       "遺跡發掘地",   20, true, {"石面怪人", 600, 45,  44,  66, 0, "assets/adv/ruins_dig_site.png"}},
    {"aiosta_57f",           "愛奧斯塔57層", 25, true, {"兔子鼓手", 950, 60,  97, 139, 0, "assets/adv/aiosta_57f.png"}},
    // 掉落幣先用 exp×1.5 抓的暫定值（±20%），等你給正式數字
    {"water_canyon",         "水中峽谷",     30, true, {"粉紅小海豹", 1550,  81, 100, 145, 0, "assets/adv/water_canyon.png"}},
    {"monkey_swamp_3",       "猴子沼澤地III", 35, true, {"天使猴",     1800,  90, 110, 160, 0, "assets/adv/monkey_swamp_3.png"}, {"priest"}, 1.5},
    {"time_road_4",          "時間之路<4>",  40, true, {"妖魔隊長",   2600, 115, 140, 205, 0, "assets/adv/time_road_4.png"}, {"priest"}, 1.5},
    {"crab_beach",           "青螃蟹沙灘",   43, true, {"青螃蟹",     3000, 128, 150, 210, 0, "assets/adv/crab_beach.png"}, {"icelightning"}, 1.5},
    {"dragon_hunting_ground","龍族狩獵場",   45, true, {"青龍",       3200, 135, 165, 240, 0, "assets/monster/norm_4.png"}},
    {"lab_c1",               "研究所C-1",     50, true, {"洛伊德",    4400, 168, 210, 260, 0, "assets/adv/lab_c1.png"}},
    {"silent_graveyard",     "死靜墓地",     55, true, {"遊魂",       7100, 220, 220, 290, 0, "assets/adv/silent_graveyard.png"}, {"icelightning", "priest"}, 1.5},
    // 60等起怪物開始有防禦力（算法：傷害－防禦力，至少1；防禦力＝建議等級、零投資、最弱職業平均傷害的100%）
    {"lab_201",              "研究所201號房", 60, true, {"燒杯怪",   11000, 255, 305, 380, 208, "assets/adv/lab_201.png"}},
    {"noble_ave_east",       "名人大道東部區域", 65, true, {"搞怪CD",     7900,  600, 217, 411, 225, "assets/adv/noble_ave_east.png"}},
    {"ruin_cliff",           "遺跡峭壁",     70, true, {"骷髏指揮官", 15300,  700, 470, 611, 317, "assets/adv/ruin_cliff.png"}, {"icelightning"}, 0.5},
    {"forgotten_road3",      "遺忘的時間之路3", 80, true, {"怨靈發條熊", 32000, 1300, 364, 546, 363, "assets/adv/forgotten_road3.png"}, {"priest"}, 1.5},
    {"trial_cave3",          "試煉洞窟III",  85, true, {"煉獄獵犬",   45000, 1800, 640, 960, 385, "assets/adv/trial_cave3.png"}, {"icelightning"}, 1.5},
    // 碼數範圍未指定，用85等(640~960)跟95等(697~1020)內插抓暫定值
    {"forgotten_road4",      "遺忘的時間之路4", 90, true, {"怨靈女巫",   53000, 2300, 668, 990, 408, "assets/adv/forgotten_road4.png"}, {"priest"}, 1.5},
    {"buddha_encounter",     "與大佛的邂逅", 95, true, {"雪女",       78500, 3200, 697, 1020, 430, "assets/adv/buddha_encounter.png"}, {"priest"}, 1.5},
    {"red_dragon_lair",      "赤翼龍巢穴",   95, true, {"赤翼龍",     53000, 2500, 4870, 7850, 830, "assets/adv/red_dragon_lair.png"}, {"icelightning"}, 1.5},
    {"dragon_lair_ruins",    "遭破壞的龍之巢穴", 100, true, {"幼年龍",     68000,  3800, 5360,  8210,  750, "assets/adv/dragon_lair_ruins.png"}},
    {"butterfly_forest1",    "蝴蝶精的森林1",   105, true, {"光明妖精",   78000,  4200, 6140,  9110,  200, "assets/adv/butterfly_forest1.png"}},
    {"dead_dragon_lair",     "死龍巢穴",        110, true, {"化石龍長老", 85000,  4750, 5600,  8450,  810, "assets/adv/dead_dragon_lair.png"}, {"priest"}, 1.5},
    {"central_road2",        "中央路2",         115, true, {"變身垃圾桶", 110800, 5510, 6500,  11800, 930, "assets/adv/central_road2.png"}, {}, 1.0, 1.0, "", 0,
        {{"etc_book_fatal",0.5},{"etc_book_rain",0.5},{"etc_book_revive",1.0}}},
    {"forgotten_road5",      "忘卻之路V",   120, true, {"忘卻的守護隊長", 141000, 7060, 8000, 10000, 1060, "assets/adv/forgotten_road5.png"}, {"icelightning"}, 1.5, 1.0, "", 0,
        {{"etc_book_firestorm",1.0},{"etc_book_toxin",1.0},{"etc_book_invis",1.0}}},
    {"ghost_ship6",          "幽靈船6",         130, true, {"幽靈船員",   152360, 7710, 7800,  13000, 1080, "assets/adv/ghost_ship6.png"}, {"priest"}, 1.5, 1.0, "", 0,
        {{"etc_book_firestorm",0.5},{"etc_book_bishop_shield",0.5},{"etc_book_invis",0.5},{"etc_book_followup",1.0}}},
    {"ghost_ship2",          "幽靈船2",         130, true, {"幽靈清潔工", 149760, 7510, 7458,  12111, 1070, "assets/adv/ghost_ship2.png"}, {"icelightning"}, 1.5, 1.0, "", 0,
        {{"etc_book_freeze",0.5},{"etc_book_poisonplus",0.5},{"etc_book_purify",0.5},{"etc_book_taunt",1.0}}},
    {"uru_city_gate",        "烏魯城入口",      135, true, {"狂暴者",     167950, 8620, 8500,  13620, 1130, "assets/adv/uru_city_gate.png"}, {}, 1.0, 1.0, "", 0,
        {{"etc_book_holy_enchant",0.5},{"etc_book_grace",0.5},{"etc_book_shockwave",0.5}}},
    {"uru_manor2",           "烏魯莊園II",      140, true, {"維壯",       173140, 8660, 9200,  13980, 1150, "assets/adv/uru_manor2.png"}, {}, 1.0, 1.0, "", 0,
        {{"etc_book_wrath",0.5},{"etc_book_toxin",0.5},{"etc_book_resist_hell",0.5},{"etc_book_poison_kill",1.0}}},
    // 140等後的三張新圖，掉落四轉技能的母書（每小時機率%，一次結算最多掉一本）
    {"griffin_highland",     "新葉城高地",      150, true, {"獅鷲獸",     257000, 8660, 10500, 14510, 1235, "assets/adv/griffin_highland.png"}, {}, 1.0, 1.0, "", 0,
        {{"etc_book_divine_strike",0.5},{"etc_book_final_velocity",0.5},{"etc_book_xbow_snipe",0.5},
         {"etc_book_burst",0.5},{"etc_book_poison_kill",2.0}}},
    // 弱火（第一張真正的火屬性弱點地圖）
    {"ice_chamber",          "冰之密室",        153, true, {"變形雪吉拉", 280000, 9300, 10850, 15010, 1295, "assets/adv/ice_chamber.png"}, {"fire"}, 1.5, 1.0, "", 0,
        {{"etc_book_retreat_plus",2.0},{"etc_book_crit_eye",0.5},{"etc_book_deathmark",0.5},{"etc_book_descent",0.5}}},
    // 怪物名稱沒指定，暫用「機械蜘蛛」（跟地圖名稱一致），之後有正式名稱再改
    {"mech_spider_cave",     "機械蜘蛛洞穴",    155, true, {"機械蜘蛛",   300000, 9300, 10910, 15210, 1340, "assets/adv/mech_spider_cave.png"}, {}, 1.0, 1.0, "", 0,
        {{"etc_book_reload",0.5},{"etc_book_ranger_snipe",0.5},{"etc_book_dance",0.5},{"etc_book_shield_mastery",2.0}}},
    // 方塊水靈：全員傷害減半；一次冒險打滿 24 小時以上才結算，額外掉落方塊濃縮液
    {"cube_water_spirit",    "方塊水靈之地",    225, true, {"方塊水靈",   10, 10, 10, 10}, {}, 1.0, 0.5, "etc_cube_essence", 24 * 3600},
};

static const MapleAdvRegionDef* maple_find_adv_region(const std::string& key) {
    for (auto& r : MAPLE_ADV_REGIONS) if (r.key == key) return &r;
    return nullptr;
}
// 地圖加成顯示用標籤：改用「屬性強弱」包裝，不直接點名職業。
// bonus_mult >= 1：怪物弱這個屬性（冰雷線＝弱冰／弱雷，僧侶線＝弱聖）；
// bonus_mult < 1：怪物反而抗這個屬性（冰雷線＝強冰／強雷，僧侶線＝強聖），例如遺跡峭壁(×0.5)就是冰雷系的不利地圖
static std::string maple_region_bonus_label(const std::vector<std::string>& bonus_jobs, double bonus_mult) {
    bool weak = bonus_mult >= 1.0;
    std::string out;
    for (auto& jk : bonus_jobs) {
        std::string label = (jk == "icelightning") ? (weak ? "弱冰／弱雷" : "強冰／強雷")
                           : (jk == "priest")       ? (weak ? "弱聖" : "強聖")
                           : (jk == "fire")         ? (weak ? "弱火" : "強火")
                           : (jk == "ice")          ? (weak ? "弱冰" : "強冰")
                           : (jk == "lightning")    ? (weak ? "弱雷" : "強雷")
                           : [&]{ const MapleJobDef* bj = maple_find_job(jk); return bj ? bj->name : jk; }();
        if (out.find(label) == std::string::npos) out += (out.empty() ? "" : "／") + label;
    }
    return out;
}

// 擊殺一隻怪物後的休息秒數（休息完才能開始打下一隻）
static const int64_t MAPLE_ADV_REST_SEC = 60;

// ─── buff 技能效果 ─────────────────────────────────────────────────────────
// 有效攻擊間隔（秒）：底攻速 − 瞬間移動/速度激發/衝鋒 縮減；下限固定 10 秒（所有職業統一）
// team_haste_lvl：隊伍（同一場首領突襲戰的所有人）裡最高的速度激發等級數值，沒有就傳0（自己吃自己的就好）
// team_fv_lvl：隊伍裡最終極速的最高等級，沒有就傳0
static int maple_eff_atk_interval(const MapleCharacter& c, double team_haste_lvl = 0.0, double team_fv_lvl = 0.0) {
    if (c.adv_atk_skill == "knight4_divine_strike") return 300; // 鬼神之擊：固定300秒一次，不受任何攻速加成（含潛能/速度激發/最終極速）影響
    double base = maple_atk_speed_sec(c, team_fv_lvl);
    double haste_lvl = std::max(maple_buff_value(c, "haste"), team_haste_lvl); // 速度激發是全體技能，隊伍裡最高的算數
    // 米伽勒的平底鍋：不吃瞬間移動、蓄能強化的攻擊間隔減免（快速法杖等「快一階」照常）
    bool is_pan = maple_equipped_key(c, "weapon") == "wpn_michael_pan";
    double cut = (is_pan ? 0.0 : maple_buff_value(c, "teleport") * 0.1)   // 瞬間移動：每級 0.1 秒 → 滿級 -2 秒
               + haste_lvl * 0.1                          // 速度激發：每級 0.1 秒 → 滿級 -3 秒（全體共享，取隊伍最高）
               + maple_buff_value(c, "charge")            // 衝鋒：每級約 0.5 秒 → 滿級 -5 秒
               + (is_pan ? 0.0 : maple_buff_value(c, "energy_boost") * 0.5)  // 蓄能強化：每級 0.5 秒（平底鍋不吃）
               + maple_buff_value(c, "ranger_gale_step") * 0.1  // 疾風步：每級 0.1 秒 → 滿級(10級) -2 秒
               + maple_pot_total(c, POT_ATK_SPEED); // 潛能「攻擊間隔」
    double floor_v = 10.0; // 攻擊間隔下限：所有職業統一最快 10 秒
    double v = base - cut;
    if (v < floor_v) v = floor_v;
    v += maple_final_velocity_penalty(maple_skill_level(c, "xbow_ranger4_speed")); // 最終極速3級限定代價：自身+8秒，不受下限保護
    if (c.adv_atk_skill == "crusader4_burst") // 鬥氣爆發：選用時才吃的攻速代價，階數×15秒，不受下限保護
        v += maple_crusader4_burst_penalty_stages(maple_skill_level(c, "crusader4_burst")) * 15.0;
    return (int)llround(v);
}
// 有效休息秒數：MAPLE_ADV_REST_SEC 秒 − 自身強化/衝鋒/無形之弓弩 的百分比縮減（合計上限 70%），
// 再扣掉續能激發的固定秒數縮減，下限 5 秒
static int maple_eff_rest_sec(const MapleCharacter& c) {
    double pct = maple_buff_value(c, "endurance")        // 自身強化：每級 2% → 滿級 20%
               + maple_buff_value(c, "charge")            // 衝鋒：每級約 0.5% → 滿級 5%
               + maple_buff_value(c, "invisible_bow")      // 無形之弓：每級 2% → 滿級 20%
               + maple_buff_value(c, "invisible_xbow")     // 無形之弩：每級 2% → 滿級 20%
               + maple_buff_value(c, "dart_kid_potion")    // 藥劑精通：每級 1% → 滿級(10級) 10%
               + maple_buff_value(c, "xbow_ranger_retreat"); // 戰場脫離：每級 4% → 滿級(10級) 40%
    if (pct > 70.0) pct = 70.0;
    double v = MAPLE_ADV_REST_SEC * (1.0 - pct / 100.0) - maple_buff_value(c, "energy_boost") // 續能激發：每級 -1 秒
             - maple_pot_total(c, POT_REST_SEC); // 潛能「冒險休息時間」
    if (v < 5.0) v = 5.0;
    // 戰場脫離+（四轉，狙擊手線）：在上面算完、套用5秒下限之後，再把「現有」休息時間乘上 (1-等級×10%)，
    // 滿級(10)=×0 完全移除；用 std::max 保底避免萬一哪裡算錯跑出負數
    double xb2_lvl = maple_skill_level(c, "xbow_ranger4_rest");
    if (xb2_lvl > 0) v = std::max(0.0, v * (1.0 - xb2_lvl * 0.10));
    return (int)llround(v);
}
// 會心之眼：除了技能係數+6%/級那層（見 maple_skill_coef_bonus_pct），每級還讓爆擊傷害+2%（滿級+20%，200%→220%）。
// crit_eye_override 傳的是「等級」不是數值，跟 maple_crit_eye_own_value 同一個單位（0~10）
static double maple_crit_eye_dmg_bonus_pct(const MapleCharacter& c, double crit_eye_override = -1.0) {
    double v = maple_crit_eye_own_value(c);
    if (crit_eye_override > v) v = crit_eye_override;
    return v * 2.0; // 每級+2%，滿級(10)+20%
}
// 會心之眼：每級額外讓爆擊機率+1%（滿級+10%），跟技能係數/爆擊傷害是同一個等級算出來的第三個效果
static double maple_crit_eye_rate_bonus_pct(const MapleCharacter& c, double crit_eye_override = -1.0) {
    double v = maple_crit_eye_own_value(c);
    if (crit_eye_override > v) v = crit_eye_override;
    return v * 1.0; // 每級+1%，滿級(10)+10%
}
// 爆擊平均加成倍率（霸王箭／強力投擲／天使祝福／會心之眼）：爆擊率 p、爆擊 (2+會心之眼加成) 倍傷害 → 平均 = 1 + p×(1+會心之眼加成)
// angel_override：同上，首領突襲戰用的隊伍最高天使祝福等級；crit_eye_override：隊伍裡會心之眼的最高等級
// 雷針（元素魔導士四轉）：必定爆擊，選用時直接把爆擊率鎖定100%
static double maple_crit_avg_mult(const MapleCharacter& c, double angel_override = -1.0, double crit_eye_override = -1.0) {
    double angel_lvl = maple_skill_level(c, "angel_blessing");
    if (angel_override > angel_lvl) angel_lvl = angel_override;
    double crit_pct = maple_buff_value(c, "eagle_eye")     // 每級 4% → 滿級 40%
                     + maple_buff_value(c, "power_throw")  // 每級 5% → 滿級 50%
                     + angel_lvl * 5.0 // 每級 5% → 滿級(5級)25%
                     + maple_buff_value(c, "xbow_ranger_scope")  // 狙擊鏡強化：每級 1% → 滿級(20級) 20%
                     + maple_skill_level(c, "dart_kid4_invis") // 無形標：每級+1%，滿級(5)+5%，一般冒險也生效
                     + maple_crit_eye_rate_bonus_pct(c, crit_eye_override); // 會心之眼：每級+1%，滿級+10%
    if (c.adv_atk_skill == "il_wizard4_lightning_needle" && maple_skill_level(c, "il_wizard4_lightning_needle") > 0)
        crit_pct = 100.0; // 雷針：必定爆擊
    double crit_dmg_bonus = maple_crit_eye_dmg_bonus_pct(c, crit_eye_override) / 100.0;
    return 1.0 + crit_pct / 100.0 * (1.0 + crit_dmg_bonus);
}

// 特定職業在某張圖有固定攻擊力倍率加成（例如僧侶在猴子沼澤地III／時間之路<4> ×1.5）
// bonus_jobs 寫的是二轉職業 key，三轉後也算（例如冰雷魔導士吃冰雷的加成、祭司吃僧侶的加成）
static double maple_adv_region_job_mult(const MapleCharacter& c, const MapleAdvRegionDef& region) {
    std::string tier2 = maple_tier2_base_job(c);
    for (auto& j : region.bonus_jobs) if (c.job == j || tier2 == j) return region.bonus_mult;
    // 橡皮榔頭：騎士裝備時，在「僧侶／祭司」享有加成的地圖也吃得到一樣的倍率
    if (c.job == "knight" && maple_equipped_key(c, "weapon") == "wpn_rubber_mallet") {
        for (auto& j : region.bonus_jobs) if (j == "priest") return region.bonus_mult;
    }
    return 1.0;
}
// 五選一附魔對照表："不使用"(空字串)查不到，直接回傳false。其他四個分別對應自己的技能key跟屬性字串
static bool maple_knight_enchant_lookup(const std::string& choice, std::string& skill_key, std::string& element) {
    if (choice == "knight_enchant_fire")      { skill_key = "knight_enchant_fire";      element = "fire";       return true; }
    if (choice == "knight_enchant_ice")       { skill_key = "knight_enchant_ice";       element = "ice";        return true; }
    if (choice == "knight_enchant_lightning") { skill_key = "knight_enchant_lightning"; element = "lightning"; return true; }
    if (choice == "knight4_holy_enchant")     { skill_key = "knight4_holy_enchant";     element = "holy";       return true; }
    return false;
}
// 這張圖對某個屬性(fire/ice/lightning/holy)是不是弱點(+1)或抗性(-1)：bonus_mult>=1＝弱、<1＝強；不相關回傳0。
// 冰雷魔導士線的地圖過去只用籠統標籤"icelightning"（冰+雷合併），拆成騎士四選一的屬性後，
// 這個籠統標籤只代表「冰」，不代表「雷」（舊圖統一移除弱雷/強雷的判定，只留冰）
static int maple_region_element_sign(const MapleAdvRegionDef& region, const std::string& element) {
    for (auto& j : region.bonus_jobs) {
        if (j == element) return region.bonus_mult >= 1.0 ? 1 : -1;
        if (element == "ice"  && j == "icelightning") return region.bonus_mult >= 1.0 ? 1 : -1;
        if (element == "holy" && j == "priest")       return region.bonus_mult >= 1.0 ? 1 : -1;
    }
    return 0;
}
// 這張圖本身是不是「天生」已經標了冰／火／雷弱點（給抗擊地獄的額外+25%用；聖屬性不算，抗擊地獄只對冰火雷生效）
static bool maple_region_has_weak_tag(const MapleAdvRegionDef& region) {
    if (region.bonus_jobs.empty() || region.bonus_mult < 1.0) return false;
    for (auto& j : region.bonus_jobs)
        if (j == "fire" || j == "ice" || j == "lightning" || j == "icelightning") return true;
    return false;
}
// 抗擊地獄（元素魔導士四轉）：把目標對某屬性的倍率往1.5鏡像拉近，封頂1.5；完全沒有屬性資料(untagged)的目標直接拉到1.5。
// 5級就是剛好鏡像翻轉到1.5封頂；已經≥1.5或鏡像後比原值更差的情況不會變動（這技能只會往有利的方向拉，不會拉差）。
// 只在野王/突襲生效，是「奪走目標抗性」的團隊共享debuff，隊伍（含自己）裡誰有點都算，取最高級
static double maple_resist_hell_apply(double original_mult, bool untagged, double level) {
    if (level <= 0) return original_mult;
    if (level > 5) level = 5;
    double target = untagged ? 1.5 : std::min(1.5, std::max(original_mult, 2.0 - original_mult));
    return original_mult + level * (target - original_mult) / 5.0;
}
// 抗擊地獄額外效果：目標本身（野王/突襲首領，或冒險地圖）已經「天生」標了冰／火／雷弱點時（聖屬性不算，不論跟你用的屬性是否相同），
// 額外給 +5%/級、滿級+25%的屬性傷害加成，疊加在上面鏡像拉近的結果之上；目標完全沒有屬性資料（untagged）則沒有這一塊
static double maple_resist_hell_tagged_extra_pct(bool tagged, double level) {
    if (!tagged || level <= 0) return 0.0;
    if (level > 5) level = 5;
    return level * 5.0;
}
// weak_element字串是不是抗擊地獄額外+25%認列的屬性（冰/火/雷；聖不算）
static bool maple_weak_element_counts_for_resist_hell(const std::string& weak_element) {
    return weak_element == "fire" || weak_element == "ice" || weak_element == "lightning";
}
// 抗擊地獄能不能對這個「攻擊者自己」的屬性生效：只有冰/火/雷算，聖完全不吃（鏡像拉近跟+25%額外都沒有）
static bool maple_resist_hell_elem_eligible(const std::string& element) {
    return element == "fire" || element == "ice" || element == "lightning";
}
// 騎士附魔對首領的克制加成：首領若標了對應的屬性弱點（weak_element），選中那個附魔的人額外±5%/級（滿級±50%，
// 弱點是+、首領目前還沒有"強屬性"的設計所以不會是負的）；resist_hell_lvl：隊伍裡抗擊地獄最高等級，會把結果往1.5拉近
// （聖光附魔完全不吃抗擊地獄，不管是鏡像拉近還是地圖/王已標記的+25%都沒有，只有冰/火/雷附魔才吃得到）
static double maple_knight_enchant_boss_bonus_pct(const MapleCharacter& c, const std::string& weak_element,
                                                  double resist_hell_lvl = 0.0) {
    if (c.job != "knight") return 0.0;
    std::string skill_key, element;
    if (!maple_knight_enchant_lookup(c.knight4_enchant_choice, skill_key, element)) return 0.0;
    bool matched = !weak_element.empty() && weak_element == element;
    double own_mult = matched ? 1.0 + maple_skill_level(c, skill_key) * 5.0 / 100.0 : 1.0;
    if (!maple_resist_hell_elem_eligible(element)) return (own_mult - 1.0) * 100.0;
    double final_mult = maple_resist_hell_apply(own_mult, !matched, resist_hell_lvl);
    return (final_mult - 1.0) * 100.0 + maple_resist_hell_tagged_extra_pct(maple_weak_element_counts_for_resist_hell(weak_element), resist_hell_lvl);
}
// 元素魔導士攻擊技能屬性對照：火焰風暴=fire、雷針=lightning、魔力爪／冰雷合擊=ice（凝冰結凍只是加成係數，不影響屬性判定）
static std::string maple_il_wizard_atk_element(const std::string& atk_skill) {
    if (atk_skill == "il_wizard4_firestorm") return "fire";
    if (atk_skill == "il_wizard4_lightning_needle") return "lightning";
    if (atk_skill == "magic_claw" || atk_skill == "il_wizard_combo") return "ice";
    return "";
}
// 元素魔導士打王時的屬性克制：王的屬性弱點正好匹配目前使用的攻擊技能屬性時，不分等級直接吃滿×1.5（跟騎士附魔的±5%/級不同，
// 魔導士的技能本身就綁死單一屬性，沒有「投入等級」這個變數可以拿來做漸進式加成）；resist_hell_lvl同樣會把沒打中/無屬性王的倍率往1.5拉近
static double maple_il_wizard_boss_weak_bonus_pct(const MapleCharacter& c, const std::string& weak_element,
                                                  double resist_hell_lvl = 0.0) {
    if (c.job != "il_wizard") return 0.0;
    std::string element = maple_il_wizard_atk_element(c.adv_atk_skill);
    if (element.empty()) return 0.0;
    bool matched = !weak_element.empty() && weak_element == element;
    double own_mult = matched ? 1.5 : 1.0;
    double final_mult = maple_resist_hell_apply(own_mult, !matched, resist_hell_lvl);
    return (final_mult - 1.0) * 100.0 + maple_resist_hell_tagged_extra_pct(maple_weak_element_counts_for_resist_hell(weak_element), resist_hell_lvl);
}
// 冒險用：抗擊地獄的額外+25%（地圖本身已有冰/火/雷弱點標記時才生效，聖不算），自己投資或租借假人取較高等級
static double maple_adv_resist_hell_extra_mult(const MapleCharacter& c, const MapleAdvRegionDef& region) {
    return 1.0 + maple_resist_hell_tagged_extra_pct(maple_region_has_weak_tag(region), maple_adv_resist_hell_lvl(c)) / 100.0;
}
// 騎士附魔（四選一：火/冰/雷屬性附魔／聖光附魔）：在對應屬性的弱點地圖額外吃一層獨立乘區+5%/級，跟 maple_job_dmg_pct_bonus
// 那層不分地區的加成是分開算的兩層乘區，只在冒險生效。火/冰/雷屬性附魔在強屬性地圖同樣-5%/級；聖光附魔目前只設計了弱點加成，
// 還沒有對稱的「強聖」懲罰（現在也還沒有任何強聖的地圖，等真的設計出來再確認是否要對稱扣）。
// 冰/火/雷附魔吃得到抗擊地獄：就算地圖原本沒有任何屬性標記（甚至是「強屬性」地圖），抗擊地獄也能把它拉成/變成弱點，
// 跟打王同一套鏡像公式，滿級直接封頂×1.5，地圖本身已經有標記再疊一層+5%/級的額外加成；聖光附魔完全不吃抗擊地獄這兩塊
static double maple_knight_enchant_region_mult(const MapleCharacter& c, const MapleAdvRegionDef& region) {
    if (c.job != "knight") return 1.0;
    std::string skill_key, element;
    if (!maple_knight_enchant_lookup(c.knight4_enchant_choice, skill_key, element)) return 1.0;
    int sign = maple_region_element_sign(region, element);
    bool matched = sign > 0;
    double own_mult = 1.0;
    if (!(element == "holy" && sign <= 0) && sign != 0) // 聖屬性目前只有弱點加成，沒有強聖懲罰
        own_mult = 1.0 + sign * maple_skill_level(c, skill_key) * 5.0 / 100.0;
    if (!maple_resist_hell_elem_eligible(element)) return own_mult; // 聖光附魔：不吃抗擊地獄
    double final_mult = maple_resist_hell_apply(own_mult, !matched, maple_adv_resist_hell_lvl(c));
    return final_mult * maple_adv_resist_hell_extra_mult(c, region);
}
// 元素魔導士在冒險的屬性克制：跟騎士附魔同一套「地圖弱點標記」概念，但魔導士沒有等級可以漸進投資，打中直接吃滿×1.5，
// 沒打中／沒有標記都是1.0（魔導士目前也沒有對應的「強屬性」怪物設計，不會被懲罰）；三個攻擊技能都是冰/火/雷，本來就吃得到抗擊地獄
static double maple_il_wizard_region_mult(const MapleCharacter& c, const MapleAdvRegionDef& region) {
    if (c.job != "il_wizard") return 1.0;
    std::string element = maple_il_wizard_atk_element(c.adv_atk_skill);
    if (element.empty()) return 1.0;
    int sign = maple_region_element_sign(region, element);
    bool matched = sign > 0;
    double own_mult = matched ? 1.5 : 1.0;
    double final_mult = maple_resist_hell_apply(own_mult, !matched, maple_adv_resist_hell_lvl(c));
    return final_mult * maple_adv_resist_hell_extra_mult(c, region);
}

// 魔法封印對「一般怪物」的傷害加成（每級+1%，滿級10%）：只在冒險/練等場景套用，跟野外首領那組+3~30%分開算
static double maple_adv_dmg_pct_bonus(const MapleCharacter& c) {
    return 1.0 + maple_skill_level(c, "mana_resist_ice") * 1.0 / 100.0;
}

// 等差懲罰：玩家等級低於建議等級「5 級以上」，超過的部分每低 1 級傷害 -1%
// 例：建議Lv35、玩家 Lv29 → 差 6 級，超過門檻 1 級 → ×0.99
// 冒險／野外首領／突襲首領共用這一套（都是用「建議等級」欄位比對玩家目前等級）
static double maple_underlevel_mult(int char_level, int suggested_level) {
    int gap = suggested_level - char_level;
    int excess = gap > 5 ? gap - 5 : 0;
    double mult = 1.0 - 0.01 * excess;
    return mult < 0.0 ? 0.0 : mult;
}
static double maple_adv_underlevel_mult(const MapleCharacter& c, const MapleAdvRegionDef& region) {
    return maple_underlevel_mult(c.level, region.suggested_level);
}

// 期望刀數估計（取代單純 ceil(hp/平均傷害)）：單純用平均傷害算，刀數越少時會系統性低估
// ──因為平均「剛好」夠在N刀內打死時，實際上常常某幾刀骰到低於平均，得多補一刀，這個效應刀數
// 越少佔比越重。改用 renewal theory 的二階修正，把傷害變異度（含爆擊）一起算進去：
//   E[刀數] ≈ hp/μ + (σ²/μ²+1)/2 （μ、σ²＝單刀有效傷害的期望值／變異數，Wald's identity 推導）
// 極端保護：
//   ①連最差一刀（min_dmg）都打得死：一定是1刀，直接回傳——這個區間刀數最少，上面的估計公式反而最不準
//   ②傷害沒有變異（min==max，例如固定傷害技能）：退回精確的 ceil(hp/μ)，否則二階修正會在零變異時多算一刀
static int maple_hits_to_kill_from_dist(double min_dmg, double max_dmg, double crit_p, double def, double hp) {
    double mu_raw  = (min_dmg + max_dmg) / 2.0 * (1.0 + crit_p);
    double min_eff = std::max(1.0, min_dmg - def);
    if (hp <= min_eff) return 1; // 保護①
    double mu = std::max(1.0, mu_raw - def);
    double ex2_raw = (min_dmg*min_dmg + min_dmg*max_dmg + max_dmg*max_dmg) / 3.0 * (1.0 + 3.0*crit_p);
    double var = std::max(0.0, ex2_raw - mu_raw*mu_raw);
    if (var < 1e-6) { // 保護②
        int hits = (int)std::ceil(hp / mu);
        return hits < 1 ? 1 : hits;
    }
    double est = hp / mu + (var / (mu*mu) + 1.0) / 2.0;
    int hits = (int)std::llround(est);
    return hits < 1 ? 1 : hits;
}
// 擊殺一隻怪物需要的攻擊次數（見 maple_hits_to_kill_from_dist 的估計公式與極端保護）
static int maple_adv_hits_to_kill(const MapleCharacter& c, const MapleAdvRegionDef& region) {
    // 天怒（主教四轉）：機制型固定傷害，不受攻擊力/爆擊/防禦/地圖加成影響，直接扣「怪物最大HP」的固定%；
    // 但還是會受等差懲罰影響（等級落差過大時，固定傷害本身也打折）
    if (c.adv_atk_skill == "bishop4_wrath") {
        double pct = maple_buff_value(c, "bishop4_wrath") * maple_adv_underlevel_mult(c, region);
        if (pct > 0) { int hits = (int)std::ceil(100.0 / pct); return hits < 1 ? 1 : hits; }
    }
    double angel_override = maple_companion_angel_override(c);
    double encourage_override = maple_companion_encourage_override(c);
    double crit_eye_override = maple_companion_crit_eye_override(c);
    int extra_wpn_atk = maple_faction_atk_bonus(c) + maple_companion_snowcrystal_bonus(c);
    double mult = maple_adv_region_job_mult(c, region)
                 * maple_knight_enchant_region_mult(c, region) // 冰火附魔：弱冰/弱雷/弱火地圖額外一層獨立乘區
                 * maple_il_wizard_region_mult(c, region) // 元素魔導士：攻擊屬性跟地圖弱點匹配時×1.5
                 * region.all_dmg_mult
                 * maple_adv_underlevel_mult(c, region)
                 * maple_adv_dmg_pct_bonus(c)
                 * (1.0 + maple_companion_magicbreak_pct(c) / 100.0); // 假人夥伴租借「魔防消除」
    double crit_p  = maple_crit_avg_mult(c, angel_override, crit_eye_override) - 1.0;
    bool adv_rain_weak = maple_skill_level(c, "dagger_kid4_rain") > 0; // 冒險沒有隊伍概念，只看自己有沒有投資毒雨
    double poison_extra_min = 0.0, poison_extra_max = 0.0;
    maple_poison_extra_dmg(c, angel_override, extra_wpn_atk, encourage_override, adv_rain_weak, poison_extra_min, poison_extra_max); // 飛毒殺/飛毒殺+：額外一下毒傷害
    double fu_extra_min = 0.0, fu_extra_max = 0.0;
    maple_followup_extra_dmg(c, angel_override, extra_wpn_atk, encourage_override, crit_p, fu_extra_min, fu_extra_max); // 補刀：額外一下不吃爆擊
    double main_min = maple_atk_power_min(c, angel_override, extra_wpn_atk, encourage_override, crit_eye_override);
    double main_max = maple_atk_power_max(c, angel_override, extra_wpn_atk, encourage_override, crit_eye_override);
    if (maple_viper_main_atk_is_poison(c)) { // 淬毒生效中的致命暗殺：額外吃毒藥瓶/毒雨加成
        double f = 1.0 + maple_viper_poison_mult_pct(c, adv_rain_weak) / 100.0;
        main_min *= f; main_max *= f;
    }
    double min_dmg = (main_min + poison_extra_min + fu_extra_min) * mult;
    double max_dmg = (main_max + poison_extra_max + fu_extra_max) * mult;
    // 換彈加速（四轉，遊俠線）：打死上一隻怪物時，把那一下的傷害帶一部分（每級10%，滿級100%）到下一隻怪物身上。
    // 這裡沒有真的模擬「連續擊殺」的鏈式狀態，近似成：穩態下每次擊殺前，HP 池先被「上一下期望傷害 × 帶傷%」扣掉一次。
    double reload_pct = maple_buff_value(c, "ranger4_reload") / 100.0;
    double eff_hp = (double)region.monster.hp;
    if (reload_pct > 0) {
        double avg_hit = (min_dmg + max_dmg) / 2.0 * (1.0 + crit_p);
        eff_hp = std::max(1.0, eff_hp - avg_hit * reload_pct);
    }
    // 火焰風暴：無視防禦力
    double eff_def = (c.adv_atk_skill == "il_wizard4_firestorm") ? 0.0 : (double)region.monster.def;
    return maple_hits_to_kill_from_dist(min_dmg, max_dmg, crit_p, eff_def, eff_hp);
}
// 純攻擊時間（不含休息）
static int64_t maple_adv_attack_secs(const MapleCharacter& c, const MapleAdvRegionDef& region) {
    return (int64_t)maple_adv_hits_to_kill(c, region)
         * maple_eff_atk_interval(c, maple_companion_haste_override(c), maple_companion_fv_override(c));
}
// 鬼神之擊：冒險時如果單次攻擊就能秒殺目標（一擊必殺才算），一次清3隻；否則跟其他技能一樣只算1隻
// （首領突襲／野外首領只有單一目標，不會走冒險這套估算，不受影響）
static int maple_adv_aoe_kill_mult(const MapleCharacter& c, const MapleAdvRegionDef& region) {
    if (c.adv_atk_skill != "knight4_divine_strike") return 1;
    return maple_adv_hits_to_kill(c, region) <= 1 ? 3 : 1;
}
// 穩態每隻循環時間 = (攻擊時間 + 休息) / 一次清幾隻，估算每小時收益用
static int64_t maple_adv_seconds_per_kill(const MapleCharacter& c, const MapleAdvRegionDef& region) {
    int64_t base = maple_adv_attack_secs(c, region) + maple_eff_rest_sec(c);
    int mult = maple_adv_aoe_kill_mult(c, region);
    return mult > 1 ? std::max((int64_t)1, base / mult) : base;
}
// elapsed_sec 內殺滿幾隻：第一隻在「攻擊時間」殺滿，之後每隻多花「攻擊時間 + 休息」；鬼神之擊一擊必殺時每輪×3隻
static int64_t maple_adv_kills_done(const MapleCharacter& c, const MapleAdvRegionDef& region, int64_t elapsed_sec) {
    int64_t atk = maple_adv_attack_secs(c, region);
    if (atk <= 0 || elapsed_sec < atk) return 0;
    int64_t cycles = (elapsed_sec - atk) / (atk + maple_eff_rest_sec(c)) + 1;
    return cycles * maple_adv_aoe_kill_mult(c, region);
}
// 祈禱：自身冒險經驗獲得量隨等級慢慢增加，滿級(20級)時 +50%（用加算，不是乘算）
static double maple_adv_prayer_pct(const MapleCharacter& c) {
    int lvl = maple_skill_level(c, "bishop_prayer");
    return 50.0 * lvl / 20.0;
}
// 冒險經驗加成合計（二段跳／瘋幣炸彈／祈禱），不含限時活動與陣營（那兩個在呼叫端單獨處理）。
// 全部用加算合併成同一個百分比，不分開乘算。
// 挑釁（四轉，夜使者線／暗夜行者線）：冒險經驗值／金錢掉落都 ×1.03~1.30，轉成等效的加法%疊在現有的%池子裡
static double maple_taunt_bonus_pct(const MapleCharacter& c) {
    double v = maple_buff_value(c, "dart_kid4_taunt");
    if (v <= 0) v = maple_buff_value(c, "dagger_kid4_sword_taunt");
    return v > 0 ? (v - 1.0) * 100.0 : 0.0;
}
static double maple_adv_exp_bonus_pct(const MapleCharacter& c) {
    return maple_buff_value(c, "dart_kid_doublejump")     // 二段跳：每級 +2%
         + maple_buff_value(c, "dagger_kid_coinshield")   // 瘋幣炸彈：跟瘋幣方向相反，每級 +2%經驗
         + std::max(maple_adv_prayer_pct(c),              // 祈禱：滿級(20級) +50%
                    maple_companion_prayer_exp_pct(c))     // 假人夥伴租借「祈禱」+25%：跟自己的祈禱取高，不疊加
         + maple_taunt_bonus_pct(c)                        // 挑釁：×1.03~1.30
         + maple_pot_total(c, POT_EXP_PCT); // 潛能「冒險經驗收益」
}
// 每隻平均瘋幣，套用「群體恢復」（每級+1%）＋瘋幣護盾（每級+1%）＋藥劑精通（每級+1%）＋幸運術（每級+2%）
// －瘋幣炸彈（只要有投點就固定-30%，經驗加成則隨等級慢慢疊加，見 maple_adv_exp_bonus_pct）＋陣營瘋幣加成（每級+1%）
static int64_t maple_adv_coins_per_kill(const MapleCharacter& c, const MapleAdvRegionDef& region) {
    double base = (region.monster.coin_min + region.monster.coin_max) / 2.0;
    double coinshield_penalty = maple_skill_level(c, "dagger_kid_coinshield") > 0 ? 30.0 : 0.0;
    double pct = maple_buff_value(c, "group_heal")
               + maple_buff_value(c, "dagger_kid_coinbomb")
               + maple_buff_value(c, "dart_kid_potion")
               + maple_buff_value(c, "dart_kid_luck")
               - coinshield_penalty
               + maple_taunt_bonus_pct(c) // 挑釁：×1.03~1.30
               + maple_faction_coin_bonus_pct(c)
               + maple_pot_total(c, POT_COIN_PCT); // 潛能「冒險瘋幣收益」
    double mult = 1.0 + pct / 100.0;
    if (mult < 0.0) mult = 0.0;
    return (int64_t)llround(base * mult);
}

// 估算每小時擊殺數／經驗／瘋幣（依「殺滿一隻才有收益」的離散模型）
// 經驗活動倍率也改成加算：×3 的活動換算成 +200%，跟陣營/二段跳/祈禱等全部加在同一個百分比裡一起套用一次乘法。
static void maple_adv_estimate(const MapleCharacter& c, const MapleAdvRegionDef& region,
                               double& kills_per_hour, double& exp_per_hour, double& coins_per_hour) {
    int64_t spk = maple_adv_seconds_per_kill(c, region);
    kills_per_hour = spk > 0 ? 3600.0 / spk : 0.0;
    double event_pct = (maple_exp_event_mult_for(c) - 1.0) * 100.0;
    exp_per_hour   = kills_per_hour * region.monster.exp
                    * (1.0 + (event_pct + maple_faction_exp_bonus_pct(c) + maple_adv_exp_bonus_pct(c)) / 100.0);
    coins_per_hour = kills_per_hour * maple_adv_coins_per_kill(c, region);
}

static bool maple_is_adventuring(const MapleCharacter& c) { return !c.adv_region.empty(); }

// 目前這場冒險已累積多少經驗／瘋幣：只計「已經殺滿的怪物數」，還在打的那隻不算
// 這趟冒險的擊殺，只有「跟經驗活動視窗有重疊的那一段時間內完成的」才吃得到活動加成——
// 出發前活動才開始、或活動中途結束你還沒結算，都只有重疊的那部分算數，不是全有全無。
// 冒險沒有時間上限，可能橫跨好幾場活動（開新一場、或手動結束舊的一場），所以連同歷史紀錄
// （maple_exp_event_history）一起算重疊，不然開下一場活動會讓前一場已經跑掉的倍率被忘記。
// 活動倍率也改成加算：×3 換算成 +200%，跟陣營/二段跳/祈禱等固定加成全部加在同一個百分比裡，只套用一次乘法。
static void maple_adv_progress(const MapleCharacter& c, int64_t& exp_out, int64_t& coins_out, int64_t& seconds_out) {
    exp_out = 0; coins_out = 0; seconds_out = 0;
    if (!maple_is_adventuring(c)) return;
    const MapleAdvRegionDef* region = maple_find_adv_region(c.adv_region);
    if (!region) return;
    time_t now = time(nullptr);
    seconds_out = std::max((time_t)0, now - c.adv_started_at);
    int64_t kills = maple_adv_kills_done(c, *region, seconds_out); // 還在打的那隻、休息中都不算
    coins_out = kills * maple_adv_coins_per_kill(c, *region);

    double fixed_pct = maple_faction_exp_bonus_pct(c) + maple_adv_exp_bonus_pct(c); // 陣營經驗%／二段跳／瘋幣護盾／祈禱

    std::vector<MapleExpEventWindow> windows = maple_exp_event_history;
    if (maple_exp_event.mult > 1.0 && maple_exp_event.start > 0)
        windows.push_back({maple_exp_event.mult, maple_exp_event.start, maple_exp_event.until, maple_exp_event.tiers});

    // 個人經驗倍率（落在倍率期間內完成的擊殺，那部分經驗再 ×mult，乘在所有加成之後）
    const MapleExpEventWindow* pw = nullptr;
    auto pit = maple_personal_exp.find((uint64_t)c.uid);
    if (pit != maple_personal_exp.end() && pit->second.mult > 1.0) pw = &pit->second;

    // 依時間切段：每段內「哪些活動視窗、個人倍率有效」固定不變
    std::vector<time_t> cuts = {c.adv_started_at, now};
    auto add_cut = [&](time_t t) { if (t > c.adv_started_at && t < now) cuts.push_back(t); };
    for (auto& w : windows) { add_cut(w.start); add_cut(w.until); }
    if (pw) { add_cut(pw->start); add_cut(pw->until); }
    std::sort(cuts.begin(), cuts.end());
    cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());

    // 冒險中雖然還沒真的升等，但分段倍率要照「一路升上去」算：
    // 依擊殺順序累積經驗，夠升一級就把模擬等級 +1，之後的擊殺用新等級的倍率
    // （不然 69 級出門一直不回來，整場活動都能吃 70 級以下的倍率）
    int sim_lv = c.level;
    double sim_exp = (double)c.exp;
    double total_exp = 0.0;
    const double base = (double)region->monster.exp;
    for (size_t si = 0; si + 1 < cuts.size(); si++) {
        time_t a = cuts[si], b = cuts[si + 1];
        int64_t seg_kills = maple_adv_kills_done(c, *region, b - c.adv_started_at)
                          - maple_adv_kills_done(c, *region, a - c.adv_started_at);
        if (seg_kills <= 0) continue;
        time_t mid = a + (b - a) / 2;
        std::vector<const MapleExpEventWindow*> act;
        for (auto& w : windows) if (w.start <= mid && mid < w.until) act.push_back(&w);
        double pmult = (pw && pw->start <= mid && mid < pw->until) ? pw->mult : 1.0;
        while (seg_kills > 0) {
            double event_pct = 0.0;
            for (auto* w : act) event_pct += (exp_tier_mult(w->tiers, w->mult, sim_lv) - 1.0) * 100.0;
            double per_kill = base * (1.0 + (fixed_pct + event_pct) / 100.0) * pmult;
            int64_t take = seg_kills;
            if (sim_lv < MAPLE_LEVEL_CAP && per_kill > 0) {
                double need = (double)maple_exp_to_next(sim_lv) - sim_exp;
                int64_t to_lv = need <= 0 ? 1 : (int64_t)std::ceil(need / per_kill);
                take = std::min(take, std::max((int64_t)1, to_lv));
            }
            total_exp += per_kill * take;
            sim_exp   += per_kill * take;
            seg_kills -= take;
            while (sim_lv < MAPLE_LEVEL_CAP && sim_exp >= (double)maple_exp_to_next(sim_lv)) {
                sim_exp -= (double)maple_exp_to_next(sim_lv);
                sim_lv++;
            }
        }
    }
    exp_out = (int64_t)llround(total_exp);
}

// ─── 野外首領：全服共用一隻，先搶先贏；用你的攻擊力決定要打多久，
//     過程中被別人先殺掉的話就無功而返（不顯示需要打多久，避免精算卡點）───────

// 掉落表一筆：per_mille=機率（千分比，1000=100%，可表示到0.1%），每筆各自獨立擲骰；
// set 大小1＝固定掉那個，>1＝從裡面隨機選一個（scroll key 或 item key 皆可，會自動判斷）
struct MapleWbDropEntry { int per_mille; std::vector<std::string> set; int qty_min = 1; int qty_max = 1; };
struct MapleWbMonsterDef {
    std::string name; int64_t hp; int64_t exp; int64_t coin_min, coin_max;
    std::vector<MapleWbDropEntry> drops;
    std::vector<int64_t> coin_choices; // 非空時：瘋幣獎勵從這些數值隨機三選一（像擲骰子），取代 coin_min~coin_max 連續隨機
};
struct MapleWbRegionDef {
    std::string key, name;
    int suggested_level;
    int respawn_min_lo, respawn_min_hi; // 重生間隔範圍（分鐘），本輪關閉時隨機決定實際值；lo==hi 就是固定值
    bool open;
    MapleWbMonsterDef boss;
    int max_winners = 3; // 這一輪最多幾人可以擊殺成功（預設3，個別首領可以覆寫）
    bool hidden_in_list = false; // true＝不在野外首領列表直接顯示／直接進入，只能透過其他入口（如夜市探索）抽到
    std::string weak_element; // ""＝無屬性弱點／"fire"/"ice"/"lightning"/"holy"，給騎士附魔的首領克制加成用
    std::string image_url; // 本地檔案路徑（assets/wb/...），空＝暫無圖
};

static const std::vector<std::string> MAPLE_WB_WPN60_SET_NO_ROD = {
    "sc_wpn_staff60", "sc_wpn_claw60", "sc_wpn_dagger60", "sc_wpn_bow60",
    "sc_wpn_xbow60", "sc_wpn_gsword60",
};
static const std::vector<std::string> MAPLE_WB_WPN20_SET_NO_ROD = {
    "sc_wpn_staff20", "sc_wpn_claw20", "sc_wpn_dagger20", "sc_wpn_bow20",
    "sc_wpn_xbow20", "sc_wpn_gsword20",
};
// 60%／20%卷軸合併成一包，隨機開出其中一張（不含棒子）
static const std::vector<std::string> MAPLE_WB_WPN60_20_SET_NO_ROD = []{
    std::vector<std::string> v = MAPLE_WB_WPN60_SET_NO_ROD;
    v.insert(v.end(), MAPLE_WB_WPN20_SET_NO_ROD.begin(), MAPLE_WB_WPN20_SET_NO_ROD.end());
    return v;
}();
// 冥界武器系列（6種一般武器類型，不含棒子／火槍／指虎）
static const std::vector<std::string> MAPLE_WB_UNDERWORLD_WPN_SET = {
    "wpn_underworld_gsword", "wpn_underworld_staff", "wpn_underworld_claw", "wpn_underworld_dagger",
    "wpn_underworld_xbow", "wpn_underworld_bow",
};
static const std::vector<std::string> MAPLE_WB_WPN_CURSE50_SET = {
    "sc_wpn_staff_curse50", "sc_wpn_claw_curse50", "sc_wpn_dagger_curse50",
    "sc_wpn_bow_curse50", "sc_wpn_xbow_curse50", "sc_wpn_gsword_curse50",
};
// 只限法杖／大劍／匕首三種類型（仙人長老掉落用）
static const std::vector<std::string> MAPLE_WB_WPN60_20_SET_3TYPE = {
    "sc_wpn_staff20", "sc_wpn_gsword20", "sc_wpn_dagger20",
    "sc_wpn_staff60", "sc_wpn_gsword60", "sc_wpn_dagger60",
};
static const std::vector<std::string> MAPLE_WB_WPN_CURSE50_SET_3TYPE = {
    "sc_wpn_staff_curse50", "sc_wpn_gsword_curse50", "sc_wpn_dagger_curse50",
};

// 依建議等級由低到高排列，清單顯示順序就是這個陣列的順序
static const std::vector<MapleWbRegionDef> MAPLE_WB_REGIONS = {
    {"coastal_grass", "海岸草叢", 5, 50, 50, true, {"紅寶王", 1000, 50, 100, 200, {
        {1000, MAPLE_WB_WPN60_SET_NO_ROD},
        {100,  {"sc_earring_curse50"}},
        {30,   {"earring_snail"}},
    }}, 3, false, "", "assets/wb/red_king.png"},
    {"subway_station3", "地鐵三號站", 15, 55, 60, true, {"冥界幽靈", 2300, 60, 150, 250, {
        {500, MAPLE_WB_WPN60_20_SET_NO_ROD},
        {100, MAPLE_WB_UNDERWORLD_WPN_SET},
        {30,  {"arm_underworld_clothes"}},
    }}, 3, false, "", "assets/wb/subway_ghost.png"},
    {"east_rock4", "東方岩石山4", 20, 65, 75, true, {"樹妖王", 3000, 85, 250, 350, {
        {1000, MAPLE_WB_WPN20_SET_NO_ROD},
        {400,  {"sc_helmet60", "sc_shoes60", "sc_clothes60"}},
        {150,  {"sc_wpn_rod_curse50"}},
        {50,   {"sc_wpn_rod60"}},
        {10,   {"wpn_rod_club"}},
    }}, 3, false, "", "assets/wb/tree_king.png"},
    {"turtle_beach", "海龜沙灘", 30, 45, 95, true, {"寄居蟹", 5000, 100, 280, 400, {
        {500, {"sc_glove_atk100"}},
        {300, {"sc_glove_sec_curse50"}},
        {100, {"sc_glove_atk20"}},
        {50,  {"sc_helmet_curse50"}},
        {5,   {"arm_crab_claw"}},
    }}, 3, false, "", "assets/wb/hermit_crab.png"},
    {"cactus_desert", "仙人掌沙漠", 35, 68, 90, true, {"仙人長老", 7327, 110, 300, 420, {
        {450, MAPLE_WB_WPN60_20_SET_3TYPE},
        {100, MAPLE_WB_WPN_CURSE50_SET_3TYPE},
        {20,  {"wpn_palm_spike"}},
        {2,   {"oh_shield_30"}},
        {2,   {"oh_bible_30"}},
        {2,   {"oh_grimoire_30"}},
    }}, 3, false, "", "assets/wb/cactus_elder.png"},
    {"ice_canyon2", "冰雪峽谷II", 40, 120, 180, true, {"雪山巨狼", 8000, 115, 320, 460, {
        {250, {"sc_shoes20"}},
        {150, {"sc_shoes_curse50"}},
        {50,  {"wpn_wolf_fang"}},
    }}},
    {"witch_forest", "女巫之森", 50, 90, 120, true, {"殭屍猴王", 15000, 450, 1200, 1800, {
        {800, {"sc_glove_sec60"}},
        {200, {"sc_glove_sec20"}},
        {50,  {"wpn_golden_staff"}},
    }}, 3, false, "", "assets/wb/zombie_monkey_king.png"},
    {"advanced_dojo", "上級修煉場", 55, 158, 180, true, {"仙人娃娃", 30000, 500, 1300, 1900, {
        {200, {"sc_helmet20"}},
        {100, {"sc_helmet_curse50"}},
        {40,  {"sc_glove_atk_curse50"}},
        {20,  {"wpn_dog_beat_stick"}},
        {2,   {"oh_scope_30"}},
        {2,   {"oh_dart_30"}},
        {2,   {"oh_dualblade_30"}},
    }}, 3, false, "", "assets/wb/doll.png"},
    // 咕咕鐘：HP 114514、經驗 114、瘋幣 514，重生 68~90 分鐘；15 樣掉落各自獨立 2%
    {"cuckoo_clock", "咕咕鐘的玩具箱", 60, 68, 90, true, {"咕咕鐘", 114514, 114, 514, 514, {
        {20, {"arm_paper_helmet"}},
        {20, {"wpn_odd_knife"}},
        {20, {"wpn_rubber_mallet"}},
        {20, {"oh_bamboo_sword"}},
        {20, {"wpn_paper_sword"}},
        {20, {"arm_sauna_robe"}},
        {20, {"wpn_sage_wand"}},
        {20, {"etc_fire_capsule"}},
        {20, {"etc_frost_capsule"}},
        {20, {"etc_poison_shroom"}},
        {20, {"etc_hunter_hat"}},
        {20, {"etc_rusty_star"}},
        {20, {"etc_nameless_sword"}},
        {20, {"etc_holy_whip"}},
        {20, {"wpn_poseidon_fork"}},
    }}, 3, false, "", "assets/wb/cuckoo_clock.png"},
    {"dead_forest4", "亡者之林IV", 65, 50, 120, true, {"厄運死神", 40000, 500, 1350, 2000, {
        {300, {"sc_clothes_curse50"}},
        {200, {"sc_clothes_curse50"}},
        {100, MAPLE_WB_WPN_CURSE50_SET},
    }}, 3, false, "", "assets/wb/doom_reaper.png"},
    {"cursed_temple", "被詛咒的神殿", 80, 300, 480, true, {"巴洛古", 135000, 2500, 8000, 12000, {
        {1000, MAPLE_WB_WPN60_SET_NO_ROD},
        {300,  {"sc_glove_atk_curse50"}},
        {150,  {"sc_glove_atk60"}},
    }}, 3, false, "", "assets/wb/balrog.png"},
    // 重生48~54小時＝2880~3240分鐘；一輪最多5人可擊殺成功（其餘首領預設3人）
    {"japan_shrine", "日本神社", 85, 2880, 3240, true, {"藍色蘑菇王", 200000, 0, 1000, 1000, {
        {800, {"sc_earring_atk100"}},
        {50,  {"sc_earring_atk_curse80"}},
        {50,  {"sc_earring_atk60"}},
        {100, {"oh_dart_10", "oh_dualblade_10", "oh_grimoire_10", "oh_bible_10", "oh_scope_10", "oh_shield_10"}},
        {300, {"wpn_spore_sword", "wpn_spore_sniper", "wpn_spore_rifle", "wpn_spore_staff"}},
        {200, {"arm_spore_shoes"}},
        {30,  {"sc_wpn_purewhite70"}},
        {30,  {"sc_equip_purewhite70"}},
    }}, 5, false, "", "assets/wb/blue_mushroom_king.png"},
    // 夜市徒步區7／7-1：兩個完全獨立的頻道（各自重生倒數、各自最多3隻黑輪王），
    // 不直接顯示在野外首領列表，只能透過「探索夜市」入口隨機抽到其中一邊查看狀態（見 maple_nmexplore_）。
    {"night_market7", "夜市徒步區7", 85, 780, 1020, true, {"黑輪王", 1459550, 10000, 100000, 250000, {
        {1000, MAPLE_WB_WPN_CURSE50_SET},
        {300,  {"sc_necklace60"}},
        {200,  {"sc_necklace_curse50"}},
        {350,  {"sc_curse_shield"}},
        {50,   {"oh_dart_10", "oh_dualblade_10", "oh_grimoire_10", "oh_bible_10", "oh_scope_10", "oh_shield_10"}},
        {30,   {"wpn_michael_pan"}},
        {50,   {"sc_equip_cleanwhite15"}},
        {50,   {"sc_wpn_cleanwhite15"}},
    }, {250000, 100000, 150000}}, 3, true, "", "assets/wb/oden_king.png"},
    {"night_market7_1", "夜市徒步區7-1", 85, 780, 1020, true, {"黑輪王", 1459550, 10000, 100000, 250000, {
        {1000, MAPLE_WB_WPN_CURSE50_SET},
        {300,  {"sc_necklace60"}},
        {200,  {"sc_necklace_curse50"}},
        {350,  {"sc_curse_shield"}},
        {50,   {"oh_dart_10", "oh_dualblade_10", "oh_grimoire_10", "oh_bible_10", "oh_scope_10", "oh_shield_10"}},
        {30,   {"wpn_michael_pan"}},
        {50,   {"sc_equip_cleanwhite15"}},
        {50,   {"sc_wpn_cleanwhite15"}},
    }, {250000, 100000, 150000}}, 3, true, "", "assets/wb/oden_king.png"},
    {"snow_valley", "雪人之谷", 90, 45, 68, true, {"雪毛怪人", 129100, 1000, 1000, 1000, {
        {400, {"sc_helmet60"}},
        {200, {"sc_helmet20"}},
        {150, {"sc_helmet_curse50"}},
        {30,  {"wpn_wolf_fang"}},
        {20,  {"wpn_dog_beat_stick"}},
        {5,   {"wpn_ice_blue_skis"}},
    }}, 3, false, "", "assets/wb/snow_yeti.png"},
    {"memory_road5", "回憶之路5", 120, 150, 220, true, {"多多", 300000, 7000, 20000, 35000, {
        {300, {"sc_helmet20"}},
        {100, {"sc_helmet_curse50"}},
        {50,  {"sc_clothes20"}},
        {50,  {"sc_earring60"}},
        {10,  {"sc_wpn_cleanwhite10"}},
        {10,  {"sc_equip_cleanwhite10"}},
        {18,  {"wpn_red_katana"}},
        {30,  {"wpn_frozen_tuna_sniper"}},
        {30,  {"wpn_dark_red_brick_rifle"}},
    }}, 3, false, "", "assets/wb/duoduo.png"},
    // 克雷塞爾莊園1／2：跟黑輪王一樣的探索規則（見 MAPLE_WB_EXPLORE_GROUPS 的 kressel_estate），
    // 莊園1最多同時1隻、莊園2最多同時2隻，其餘（hp/exp/$/重生間隔/掉落）兩邊相同。
    {"kressel_manor1", "克雷塞爾莊園1", 160, 5880, 7920, true, {"克雷塞爾", 4581500, 98000, 80000, 80000, {
        {700, {"sc_kressel_wpn10"}},
        {500, {"sc_kressel_equip10"}},
        {450, {"sc_curse_shield"}},
        {300, {"sc_equip_cleanwhite15"}},
        {300, {"sc_wpn_cleanwhite15"}},
        {200, {"sc_kressel_cleanwhite25"}},
        {100, {"sc_ring_atk_curse50"}},
    }}, 1, true, "fire", "assets/wb/kressel.png"},
    {"kressel_manor2", "克雷塞爾莊園2", 160, 5880, 7920, true, {"克雷塞爾", 4581500, 98000, 80000, 80000, {
        {700, {"sc_kressel_wpn10"}},
        {500, {"sc_kressel_equip10"}},
        {450, {"sc_curse_shield"}},
        {300, {"sc_equip_cleanwhite15"}},
        {300, {"sc_wpn_cleanwhite15"}},
        {200, {"sc_kressel_cleanwhite25"}},
        {100, {"sc_ring_atk_curse50"}},
    }}, 2, true, "fire", "assets/wb/kressel.png"},
};

// 本伺服器野外首領：區域 key 後面接「@伺服器ID」（例：japan_shrine@1392583413717930174），
// 每個伺服器各自一套重生／擊殺數，只有在那個伺服器裡按按鈕才能打；一輪名額＝全服版 ÷3 無條件進位。
static std::string maple_wb_base_key(const std::string& key) {
    size_t at = key.find('@');
    return at == std::string::npos ? key : key.substr(0, at);
}
static uint64_t maple_wb_scope_guild(const std::string& key) {
    size_t at = key.find('@');
    if (at == std::string::npos) return 0;
    try { return std::stoull(key.substr(at + 1)); } catch (...) { return 0; }
}
static std::string maple_wb_scoped_key(const std::string& base, uint64_t gid) {
    return gid ? base + "@" + std::to_string(gid) : base;
}
static const MapleWbRegionDef* maple_find_wb_region(const std::string& key) {
    std::string base = maple_wb_base_key(key);
    for (auto& r : MAPLE_WB_REGIONS) if (r.key == base) return &r;
    return nullptr;
}
static int maple_wb_max_winners(const std::string& key) {
    const MapleWbRegionDef* r = maple_find_wb_region(key);
    int mw = r ? r->max_winners : 3;
    return maple_wb_scope_guild(key) ? (mw + 2) / 3 : mw;
}

// ─── 野王寶箱 ────────────────────────────────────────────────────────────────
// 每隻野外首領一種寶箱（夜市7／7-1、克雷塞爾莊園1／2 掉落表相同，各算一種）。
// 開啟＝打贏那隻首領一次的掉落：掉落表每一筆照原本機率各自獨立擲骰（跟實際擊殺完全相同），
// 所以可能開出好幾樣，也可能什麼都沒有；不含瘋幣、經驗值。主要給管理員發補償用（商店不賣）。
// item_id 用 880001 起，跟一般道具（96xxx／97xxx／99xxx）和強化裝備交易臨時ID（9億起）都離很遠。
struct MapleBoxDef { std::string key, name; int item_id; std::string wb_region; };
static const std::vector<MapleBoxDef> MAPLE_BOXES = {
    {"box_wb_coastal_grass",   "紅寶王寶箱",     880001, "coastal_grass"},
    {"box_wb_subway_station3", "冥界幽靈寶箱",   880002, "subway_station3"},
    {"box_wb_east_rock4",      "樹妖王寶箱",     880003, "east_rock4"},
    {"box_wb_turtle_beach",    "寄居蟹寶箱",     880004, "turtle_beach"},
    {"box_wb_cactus_desert",   "仙人長老寶箱",   880005, "cactus_desert"},
    {"box_wb_ice_canyon2",     "雪山巨狼寶箱",   880006, "ice_canyon2"},
    {"box_wb_witch_forest",    "殭屍猴王寶箱",   880007, "witch_forest"},
    {"box_wb_advanced_dojo",   "仙人娃娃寶箱",   880008, "advanced_dojo"},
    {"box_wb_dead_forest4",    "厄運死神寶箱",   880009, "dead_forest4"},
    {"box_wb_cursed_temple",   "巴洛古寶箱",     880010, "cursed_temple"},
    {"box_wb_japan_shrine",    "藍色蘑菇王寶箱", 880011, "japan_shrine"},
    {"box_wb_night_market",    "黑輪王寶箱",     880012, "night_market7"},
    {"box_wb_snow_valley",     "雪毛怪人寶箱",   880013, "snow_valley"},
    {"box_wb_memory_road5",    "多多寶箱",       880014, "memory_road5"},
    {"box_wb_kressel",         "克雷塞爾寶箱",   880015, "kressel_manor1"},
    {"box_wb_cuckoo_clock",    "咕咕鐘寶箱",     880016, "cuckoo_clock"},
};
static const MapleBoxDef* maple_find_box(const std::string& key) {
    for (auto& b : MAPLE_BOXES) if (b.key == key) return &b;
    return nullptr;
}
static const MapleBoxDef* maple_find_box_by_id(int id) {
    for (auto& b : MAPLE_BOXES) if (b.item_id == id) return &b;
    return nullptr;
}
// 某個野外首領地區（可含 @伺服器 後綴）對應的寶箱。夜市7-1、克雷塞爾莊園2 沒有自己的寶箱，
// 掉落表跟夜市7／莊園1 相同，用首領名稱對到同一種寶箱。
static const MapleBoxDef* maple_box_for_wb_region(const std::string& region_key) {
    std::string base = maple_wb_base_key(region_key);
    for (auto& b : MAPLE_BOXES) if (b.wb_region == base) return &b;
    const MapleWbRegionDef* r = maple_find_wb_region(base);
    if (!r) return nullptr;
    for (auto& b : MAPLE_BOXES) {
        const MapleWbRegionDef* br = maple_find_wb_region(b.wb_region);
        if (br && br->boss.name == r->boss.name) return &b;
    }
    return nullptr;
}
// 掉落活動目前每次擊殺給幾個寶箱，0＝沒有活動
static int maple_drop_event_boxes() {
    return maple_drop_event.until > time(nullptr) ? maple_drop_event.mult : 0;
}
// 掉落 key（卷軸或裝備）的顯示名稱
static std::string maple_drop_key_name(const std::string& key) {
    if (const MapleScrollDef* s = maple_find_scroll(key)) return s->name;
    if (const MapleItemDef* it = maple_find_item(key)) return it->name;
    return key;
}
// 寶箱內容說明：列出可能開出的東西（不顯示機率），多選一的列出第一個＋「等N種隨機一個」
static std::string maple_box_contents_text(const MapleBoxDef& b) {
    const MapleWbRegionDef* r = maple_find_wb_region(b.wb_region);
    if (!r) return "（內容遺失）";
    std::string out;
    for (auto& d : r->boss.drops) {
        if (d.set.empty()) continue;
        std::string name = maple_drop_key_name(d.set[0]);
        if (d.set.size() > 1) name += " 等" + std::to_string(d.set.size()) + "種隨機一個";
        out += "　• " + name + "\n";
    }
    return out.empty() ? "（沒有內容）" : out;
}
// 開一個寶箱：扣 1 個，照首領掉落表每一筆各自擲骰，掉到的放進背包，回傳結果文字；
// ok=false 表示沒開成功（沒有寶箱等）。呼叫前需持有 data_mutex。
static std::string maple_box_open_locked(MapleCharacter& c, const std::string& box_key, bool& ok) {
    ok = false;
    const MapleBoxDef* b = maple_find_box(box_key);
    if (!b) return "❌ 找不到這個寶箱。";
    auto bit = c.boxes.find(box_key);
    if (bit == c.boxes.end() || bit->second <= 0) return "❌ 你沒有" + b->name + "。";
    const MapleWbRegionDef* r = maple_find_wb_region(b->wb_region);
    if (!r) return "❌ 寶箱內容遺失，請通知管理員。";

    static std::mt19937 box_rng(std::random_device{}());
    std::vector<std::string> got;
    for (auto& d : r->boss.drops) {
        if (d.set.empty()) continue;
        if (std::uniform_int_distribution<int>(0, 999)(box_rng) >= d.per_mille) continue;
        const std::string& key = d.set.size() == 1 ? d.set[0]
            : d.set[std::uniform_int_distribution<int>(0, (int)d.set.size() - 1)(box_rng)];
        if (const MapleScrollDef* sd = maple_find_scroll(key))  { c.scrolls[key]++;   got.push_back(sd->name); }
        else if (const MapleItemDef* it = maple_find_item(key)) { c.equipment[key]++; got.push_back(it->name); }
    }

    if (--bit->second <= 0) c.boxes.erase(bit);
    ok = true;
    std::string out = "🎁 打開了 **" + b->name + "**";
    if (got.empty()) return out + "，可惜什麼都沒有掉……";
    out += "，獲得：";
    for (auto& g : got) out += "\n　• **" + g + "** ×1";
    return out;
}

// 這隻首領目前記錄到的「上次被討伐時間」，0＝從未被討伐過。呼叫前需持有 data_mutex。
static time_t maple_wb_dead_since_locked(const std::string& region_key) {
    auto it = maple_wb_state.find(region_key);
    return it == maple_wb_state.end() ? 0 : it->second.dead_since;
}
// 首領目前是否生成中可挑戰（動態依重生間隔推算，不需要背景計時器）。呼叫前需持有 data_mutex。
static bool maple_wb_is_up_locked(const std::string& region_key, time_t now) {
    auto it = maple_wb_state.find(region_key);
    time_t dead_since   = it == maple_wb_state.end() ? 0 : it->second.dead_since;
    int    respawn_secs = it == maple_wb_state.end() ? 0 : it->second.respawn_secs;
    if (dead_since == 0) return true;
    if (respawn_secs <= 0) { // 舊存檔沒有這個欄位時的保底：用區域重生下限
        const MapleWbRegionDef* r = maple_find_wb_region(region_key);
        respawn_secs = (r ? r->respawn_min_lo : 60) * 60;
    }
    return now - dead_since >= respawn_secs;
}
static bool maple_wb_is_up(const std::string& region_key, time_t now) {
    std::lock_guard<std::mutex> lk(data_mutex);
    return maple_wb_is_up_locked(region_key, now);
}

static bool maple_is_wb_fighting(const MapleCharacter& c) { return !c.wb_region.empty(); }

// 目前有幾個人正在挑戰這個區域的首領（呼叫前不可持有 data_mutex）
static int maple_wb_hunters_count(const std::string& region_key) {
    std::lock_guard<std::mutex> lk(data_mutex);
    int n = 0;
    for (auto& [uid, c] : maple_data) if (c.wb_region == region_key) n++;
    return n;
}

// 每一輪野外首領最多幾個人可以擊殺成功並獲得獎勵；湊滿這個人數後才關閉本輪、開始算重生
static const int MAPLE_WB_MAX_WINNERS = 3;

// 隊伍（正在挑戰同一隻首領的所有人）裡，某個 buff 技能的最高數值；呼叫前必須持有 data_mutex
static double maple_wb_team_skill_max_locked(const std::string& region_key, const std::string& skill_key) {
    double best = 0.0;
    for (auto& [uid, c] : maple_data) {
        if (c.wb_region != region_key) continue;
        double v = maple_buff_value(c, skill_key);
        if (v > best) best = v;
    }
    return best;
}
// 「會心之眼」系列隊伍最高等級：不同職業各自的同名技能(見 maple_crit_eye_skill_keys)取最高
static double maple_wb_team_crit_eye_max_locked(const std::string& region_key) {
    double best = 0.0;
    for (auto& k : maple_crit_eye_skill_keys()) best = std::max(best, maple_wb_team_skill_max_locked(region_key, k));
    return best;
}
// 聖靈祈禱（主教四轉）：依照施放者自己的智力算出的實際加成數值（不是等級）——每級+0.00025%/級/點智力，滿級(10)=0.0025%/點
static double maple_grace_prayer_value(const MapleCharacter& c) {
    return (double)c.int_stat * maple_buff_value(c, "bishop4_grace");
}
// 隊伍裡每個人各自算出的聖靈祈禱數值，取最高的那個（不是取最高等級，因為還跟施放者自己的智力有關）
static double maple_wb_team_grace_max_locked(const std::string& region_key) {
    double best = 0.0;
    for (auto& [uid, c] : maple_data) {
        if (c.wb_region != region_key) continue;
        best = std::max(best, maple_grace_prayer_value(c));
    }
    return best;
}

// 打贏這隻首領需要多少秒：跟冒險同一套「平均傷害＋爆擊期望」模型算完一次（不含休息，一次性戰鬥）。
// 詛咒術／法力抗性：對首領傷害加成，直接縮短需要的攻擊次數；遇強則強／偽裝術：找到首領後可挑戰時間延長，直接縮短總耗時。
// 速度激發／詛咒術／天使祝福是全體技能：隊伍裡誰有點，全隊在這場戰鬥都吃得到（取隊伍最高等級，不重複疊加）。
static int64_t maple_wb_kill_secs(const MapleCharacter& c, const MapleWbRegionDef& region) {
    const MapleWbMonsterDef& boss = region.boss;
    bool teamed = !c.wb_region.empty();
    double team_curse_a = teamed ? maple_wb_team_skill_max_locked(c.wb_region, "curse_assassin") : 0.0;
    double team_curse_b = teamed ? maple_wb_team_skill_max_locked(c.wb_region, "curse_bandit")   : 0.0;
    double team_angel   = teamed ? maple_wb_team_skill_max_locked(c.wb_region, "angel_blessing") : 0.0;
    double team_haste   = teamed ? maple_wb_team_skill_max_locked(c.wb_region, "haste")           : 0.0;
    double team_encourage = teamed ? maple_wb_team_skill_max_locked(c.wb_region, "crusader_encourage") : 0.0;
    double team_prayer    = teamed ? maple_wb_team_skill_max_locked(c.wb_region, "bishop_prayer")      : 0.0;
    double team_magic_break = teamed ? maple_wb_team_skill_max_locked(c.wb_region, "knight_magic_break") : 0.0;
    double team_crit_eye = teamed ? maple_wb_team_crit_eye_max_locked(c.wb_region) : 0.0;
    double team_fv       = teamed ? maple_wb_team_skill_max_locked(c.wb_region, "xbow_ranger4_speed") : 0.0;
    double team_resist_hell = teamed ? maple_wb_team_skill_max_locked(c.wb_region, "il_wizard4_resist_hell") : 0.0;
    double team_grace       = teamed ? maple_wb_team_grace_max_locked(c.wb_region) : 0.0;
    bool   team_rain_weak   = teamed && maple_wb_team_skill_max_locked(c.wb_region, "dagger_kid4_rain") > 0;

    // 天怒（主教四轉）：機制型固定傷害，不受攻擊力/爆擊/防禦/首領傷害加成影響，直接扣「首領最大HP」的固定%；
    // 但還是會受等差懲罰影響（等級落差過大時，固定傷害本身也打折）
    if (c.adv_atk_skill == "bishop4_wrath") {
        double pct = maple_buff_value(c, "bishop4_wrath") / 1000.0 * maple_underlevel_mult(c.level, region.suggested_level);
        if (pct > 0) {
            int hits = (int)std::ceil(100.0 / pct);
            int64_t secs = (int64_t)hits * maple_eff_atk_interval(c, team_haste, team_fv);
            double time_bonus = maple_buff_value(c, "strong_berserker") + maple_buff_value(c, "strong_page")
                               + maple_buff_value(c, "disguise_brawler");
            if (time_bonus > 0) secs = (int64_t)std::ceil(secs * (1.0 - std::min(70.0, time_bonus) / 100.0));
            return secs < 1 ? 1 : secs;
        }
    }

    // 刺客／俠盜的詛咒術視為同一個技能，不疊加，全隊只取最高
    double boss_dmg_bonus = std::max({maple_buff_value(c, "curse_assassin"), maple_buff_value(c, "curse_bandit"),
                                      team_curse_a, team_curse_b})
                           + std::max(maple_buff_value(c, "crusader_encourage"), team_encourage)
                           + std::max(maple_buff_value(c, "bishop_prayer"),      team_prayer)
                           + maple_buff_value(c, "mana_resist_ice")
                           + maple_buff_value(c, "crusader4_descent") // 英雄降臨：自己的首領傷害加成，不與隊友共享
                           + maple_skill_level(c, "xbow_ranger4_speed") * 6.0 // 最終極速：自己的首領傷害+6%/級（滿級+30%），不與隊友共享
                           + maple_skill_level(c, "ranger4_reload") * 2.0 // 換彈加速：自己的首領傷害+2%/級（滿級+20%），不與隊友共享
                           + std::max(maple_grace_prayer_value(c), team_grace) // 聖靈祈禱：施放者智力×等級%，全隊取算出來最高的那個
                           + maple_skill_level(c, "dart_kid4_invis") * 2.0 // 無形標：自己的首領傷害+2%/級（滿級+10%），不與隊友共享
                           + maple_knight_enchant_boss_bonus_pct(c, region.weak_element, team_resist_hell) // 騎士附魔：首領有對應屬性弱點時+5%/級，抗擊地獄會把結果拉近1.5
                           + maple_il_wizard_boss_weak_bonus_pct(c, region.weak_element, team_resist_hell) // 元素魔導士：打中弱點屬性直接吃滿+50%，抗擊地獄同樣會拉近1.5
                           + maple_pot_total(c, POT_BOSS_DMG); // 潛能「BOSS傷害」
    // 魔防消除：法師系隊友吃得到，騎士本人（見習騎士／騎士線）也吃得到自己的這份首領傷害加成
    if (maple_base_job(c) == "mage" || maple_tier2_base_job(c) == "page") boss_dmg_bonus += team_magic_break;

    double mult = (1.0 + boss_dmg_bonus / 100.0) * maple_underlevel_mult(c.level, region.suggested_level);
    double crit_p  = maple_crit_avg_mult(c, team_angel, team_crit_eye) - 1.0;
    double dm_extra_min = 0.0, dm_extra_max = 0.0;
    maple_deathmark_extra_dmg(c, team_angel, 0, team_encourage, dm_extra_min, dm_extra_max); // 閃。索命：boss限定的額外一下
    double poison_extra_min = 0.0, poison_extra_max = 0.0;
    maple_poison_extra_dmg(c, team_angel, 0, team_encourage, team_rain_weak, poison_extra_min, poison_extra_max); // 飛毒殺/飛毒殺+：額外一下毒傷害
    double fu_extra_min = 0.0, fu_extra_max = 0.0;
    maple_followup_extra_dmg(c, team_angel, 0, team_encourage, crit_p, fu_extra_min, fu_extra_max); // 補刀：額外一下不吃爆擊
    double main_min = maple_atk_power_min(c, team_angel, 0, team_encourage, team_crit_eye);
    double main_max = maple_atk_power_max(c, team_angel, 0, team_encourage, team_crit_eye);
    if (maple_viper_main_atk_is_poison(c)) { // 淬毒生效中的致命暗殺：額外吃毒藥瓶/毒雨加成
        double f = 1.0 + maple_viper_poison_mult_pct(c, team_rain_weak) / 100.0;
        main_min *= f; main_max *= f;
    }
    double min_dmg = (main_min + dm_extra_min + poison_extra_min + fu_extra_min) * mult;
    double max_dmg = (main_max + dm_extra_max + poison_extra_max + fu_extra_max) * mult;
    int hits = maple_hits_to_kill_from_dist(min_dmg, max_dmg, crit_p, 0.0, (double)boss.hp);
    int64_t secs = (int64_t)hits * maple_eff_atk_interval(c, team_haste, team_fv);

    double time_bonus = maple_buff_value(c, "strong_berserker") + maple_buff_value(c, "strong_page")
                       + maple_buff_value(c, "disguise_brawler");
    if (time_bonus > 0) secs = (int64_t)std::ceil(secs * (1.0 - std::min(70.0, time_bonus) / 100.0));
    return secs < 1 ? 1 : secs;
}

// 共用的野外首領亂數產生器（隨機重生秒數用；各處都要用這個，不能用裸的 rand()）
static std::mt19937& maple_wb_rng() {
    static std::mt19937 gen(std::random_device{}());
    return gen;
}

// 討伐獎勵瘋幣：coin_choices 非空就從裡面隨機三選一（像擲骰子，如黑輪王），否則維持原本 coin_min~coin_max 連續隨機
static int64_t maple_wb_coin_gain(const MapleWbMonsterDef& boss, std::mt19937& rng) {
    if (!boss.coin_choices.empty())
        return boss.coin_choices[std::uniform_int_distribution<int>(0, (int)boss.coin_choices.size() - 1)(rng)];
    return std::uniform_int_distribution<int64_t>(boss.coin_min, boss.coin_max)(rng);
}

// 全服共用的首領狀態，存在獨立檔案（key 不是玩家 uid，不能塞進 maple_data.json 的每人物件迴圈裡）
static const std::string MAPLE_WB_STATE_FILE = "maple_wb_state.json";
static void save_maple_wb_state() {
    nlohmann::json j;
    { std::lock_guard<std::mutex> lk(data_mutex);
      for (auto& [key, st] : maple_wb_state)
          j[key] = {{"dead_since", (int64_t)st.dead_since}, {"round_kills", st.round_kills},
                     {"respawn_secs", st.respawn_secs}, {"total_kills", st.total_kills}};
    }
    std::lock_guard<std::mutex> io_lk(io_mutex);
    atomic_write(MAPLE_WB_STATE_FILE, j.dump(2));
}
static void load_maple_wb_state() {
    std::ifstream f(MAPLE_WB_STATE_FILE);
    if (!f.is_open()) return;
    try {
        nlohmann::json j; f >> j;
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [key, v] : j.items()) {
            MapleWorldBossState st;
            st.dead_since   = (time_t)v.value("dead_since", (int64_t)0);
            st.round_kills  = v.value("round_kills", 0);
            st.respawn_secs = v.value("respawn_secs", 0);
            st.total_kills  = v.value("total_kills", (int64_t)0);
            maple_wb_state[key] = st;
        }
    } catch (...) {}
}

// 全服共用的陣營等級/經驗，存在獨立檔案（key 是陣營key，不是玩家 uid）
static const std::string MAPLE_FACTION_STATE_FILE = "maple_faction_state.json";
static void save_maple_faction_state() {
    nlohmann::json j;
    { std::lock_guard<std::mutex> lk(data_mutex);
      for (auto& [key, st] : maple_faction_state)
          j[key] = {{"level", st.level}, {"exp", st.exp},
                     {"atk_pts", st.atk_pts}, {"exp_pts", st.exp_pts}, {"coin_pts", st.coin_pts}};
    }
    std::lock_guard<std::mutex> io_lk(io_mutex);
    atomic_write(MAPLE_FACTION_STATE_FILE, j.dump(2));
}
static void load_maple_faction_state() {
    std::ifstream f(MAPLE_FACTION_STATE_FILE);
    if (!f.is_open()) return;
    try {
        nlohmann::json j; f >> j;
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [key, v] : j.items()) {
            MapleFactionState st;
            st.level    = v.value("level", 0);
            st.exp      = v.value("exp", (int64_t)0);
            st.atk_pts  = v.value("atk_pts", 0);
            st.exp_pts  = v.value("exp_pts", 0);
            st.coin_pts = v.value("coin_pts", 0);
            // 上限調整：等級最多 45；每項 buff 最多 15 點，超過的退回成未分配點數
            if (st.level > MAPLE_FACTION_MAX_LEVEL) { st.level = MAPLE_FACTION_MAX_LEVEL; st.exp = 0; }
            st.atk_pts  = std::min(st.atk_pts,  MAPLE_FACTION_MAX_PTS);
            st.exp_pts  = std::min(st.exp_pts,  MAPLE_FACTION_MAX_PTS);
            st.coin_pts = std::min(st.coin_pts, MAPLE_FACTION_MAX_PTS);
            maple_faction_state[key] = st;
        }
    } catch (...) {}
}

// ─── 個人經驗倍率（擁有者私下給單一玩家，不在任何畫面顯示） ─────────────────────────
// 只影響冒險經驗：這趟冒險裡，落在 [start, until] 期間內完成的擊殺，經驗再 ×mult（乘在所有加成之後）。
// 預估畫面不會算進去，所以玩家本人跟其他人都看不出來。用 !個人經驗 設定（只有擁有者、回覆一律私訊）。
static const std::string MAPLE_PERSONAL_EXP_FILE = "maple_exp_personal.json";
static void save_maple_personal_exp() {
    nlohmann::json j = nlohmann::json::object();
    { std::lock_guard<std::mutex> lk(data_mutex);
      for (auto& [uid, w] : maple_personal_exp)
          j[std::to_string(uid)] = {{"mult", w.mult}, {"start", (int64_t)w.start}, {"until", (int64_t)w.until}}; }
    std::lock_guard<std::mutex> io_lk(io_mutex);
    atomic_write(MAPLE_PERSONAL_EXP_FILE, j.dump(2));
}
static void load_maple_personal_exp() {
    std::ifstream f(MAPLE_PERSONAL_EXP_FILE);
    if (!f.is_open()) return;
    try {
        nlohmann::json j; f >> j;
        std::lock_guard<std::mutex> lk(data_mutex);
        maple_personal_exp.clear();
        for (auto& [k, v] : j.items()) {
            MapleExpEventWindow w;
            w.mult  = v.value("mult", 1.0);
            w.start = (time_t)v.value("start", (int64_t)0);
            w.until = (time_t)v.value("until", (int64_t)0);
            maple_personal_exp[std::stoull(k)] = w;
        }
    } catch (...) {}
}
static const std::string MAPLE_EXP_EVENT_FILE = "maple_exp_event.json";
static void save_maple_exp_event() {
    nlohmann::json j;
    { std::lock_guard<std::mutex> lk(data_mutex);
      j["mult"] = maple_exp_event.mult; j["start"] = (int64_t)maple_exp_event.start;
      j["until"] = (int64_t)maple_exp_event.until;
      j["tiers"] = nlohmann::json::array();
      for (auto& t : maple_exp_event.tiers) j["tiers"].push_back({t.first, t.second});
      nlohmann::json hist = nlohmann::json::array();
      for (auto& w : maple_exp_event_history) {
          nlohmann::json th = nlohmann::json::array();
          for (auto& t : w.tiers) th.push_back({t.first, t.second});
          hist.push_back({{"mult", w.mult}, {"start", (int64_t)w.start}, {"until", (int64_t)w.until}, {"tiers", th}});
      }
      j["history"] = hist; }
    std::lock_guard<std::mutex> io_lk(io_mutex);
    atomic_write(MAPLE_EXP_EVENT_FILE, j.dump(2));
}
static void load_maple_exp_event() {
    std::ifstream f(MAPLE_EXP_EVENT_FILE);
    if (!f.is_open()) return;
    try {
        nlohmann::json j; f >> j;
        std::lock_guard<std::mutex> lk(data_mutex);
        maple_exp_event.mult  = j.value("mult", 1.0);
        maple_exp_event.start = (time_t)j.value("start", (int64_t)0);
        maple_exp_event.until = (time_t)j.value("until", (int64_t)0);
        maple_exp_event.tiers.clear();
        if (j.contains("tiers") && j["tiers"].is_array())
            for (auto& t : j["tiers"]) if (t.is_array() && t.size() == 2) maple_exp_event.tiers.push_back({t[0].get<int>(), t[1].get<double>()});
        maple_exp_event_history.clear();
        if (j.contains("history") && j["history"].is_array()) {
            for (auto& hv : j["history"]) {
                MapleExpEventWindow w;
                w.mult  = hv.value("mult", 1.0);
                w.start = (time_t)hv.value("start", (int64_t)0);
                w.until = (time_t)hv.value("until", (int64_t)0);
                if (hv.contains("tiers") && hv["tiers"].is_array())
                    for (auto& t : hv["tiers"]) if (t.is_array() && t.size() == 2) w.tiers.push_back({t[0].get<int>(), t[1].get<double>()});
                maple_exp_event_history.push_back(w);
            }
        }
    } catch (...) {}
}
static const std::string MAPLE_DROP_EVENT_FILE = "maple_drop_event.json";
static void save_maple_drop_event() {
    nlohmann::json j;
    { std::lock_guard<std::mutex> lk(data_mutex);
      j["mult"] = maple_drop_event.mult; j["until"] = (int64_t)maple_drop_event.until; }
    std::lock_guard<std::mutex> io_lk(io_mutex);
    atomic_write(MAPLE_DROP_EVENT_FILE, j.dump(2));
}
static void load_maple_drop_event() {
    std::ifstream f(MAPLE_DROP_EVENT_FILE);
    if (!f.is_open()) return;
    try {
        nlohmann::json j; f >> j;
        std::lock_guard<std::mutex> lk(data_mutex);
        maple_drop_event.mult  = j.value("mult", 0);
        maple_drop_event.until = (time_t)j.value("until", (int64_t)0);
    } catch (...) {}
}
// maple_exp_event_archive_current() 的實作移到 handlers_maple.cpp（這裡只保留 forward
// declaration via handler_decls.h）——因為它是非 static/inline 的一般函式，maple.h 現在
// 被多個 TU include 時會造成重複定義（LNK2005）。

// ─── 突襲首領（多人組隊房間）────────────────────────────────────────────────────
// 選王 → 開房間／加入房間（上限6人，同一隻可以多間並行）→ 隊長開始討伐（自動計算，不用一直點）
// → 每討伐 5 分鐘需要任一人簽到才會繼續累計，沒人簽到就暫停在那個時間點，不會倒扣進度
// → 打滿血量後隊長按結算，所有還在房間裡的人各自獨立擲一次獎勵／掉落。

static const int     MAPLE_RAID_ROOM_MAX_MEMBERS      = 6;
static const int64_t MAPLE_RAID_CHECKIN_INTERVAL_SEC  = 300; // 每 5 分鐘

// 每人每週免費「完成結算」2 場突襲首領；可以花瘋幣在特殊商店買額外次數（一週最多買4次，每次+1）
// 額外次數價格採階梯制：第1、2次各 10000 瘋幣，第3、4次各 50000 瘋幣
static const int     MAPLE_RAID_WEEKLY_BASE_ATTEMPTS = 2;
static const int     MAPLE_RAID_EXTRA_ATTEMPT_MAX_BUYS = 4; // 一週最多購買次數（每次都是 +1 次突襲）
static int64_t maple_raid_extra_attempt_price(int bought_times) {
    return bought_times < 2 ? 10000 : 50000;
}
// 突襲首領材料兌換潛能方塊：狼王象徵／女皇象徵目前唯一的用途
static const int MAPLE_WOLF_TOKEN_CUBE_RATE    = 10; // 1 個狼王象徵 → 10 顆潛能方塊
static const int MAPLE_EMPRESS_TOKEN_CUBE_RATE = 25; // 1 個女皇象徵 → 25 顆潛能方塊
static const int MAPLE_FLAME_TOKEN_CUBE_RATE   = 40; // 1 個炎魔象徵 → 40 顆潛能方塊
// 備用副武器（不能賣給遊戲換瘋幣）兌換潛能方塊：10等「新手訓練用」50顆、30等正式版100顆
static const int MAPLE_OFFHAND_CUBE_RATE_TRAINEE = 50;
static const int MAPLE_OFFHAND_CUBE_RATE_REAL    = 100;
static int maple_offhand_cube_rate(const MapleItemDef& it) {
    return it.level_req >= 30 ? MAPLE_OFFHAND_CUBE_RATE_REAL : MAPLE_OFFHAND_CUBE_RATE_TRAINEE;
}
// 跟代幣商店同一套週次算法：每週二早上08:00(UTC+8) = 週二00:00 UTC 重置
static int64_t maple_raid_week_now() { return ((int64_t)time(nullptr) - 5 * 86400) / 604800; }
// 如果角色記錄的還是舊的一週，重置本週已使用次數／已購買額外次數
static void maple_raid_week_reset_if_needed(MapleCharacter& c) {
    int64_t wk = maple_raid_week_now();
    if (c.raid_week_id != wk) { c.raid_week_id = wk; c.raid_week_used = 0; c.raid_week_extra = 0; }
}
static int maple_raid_week_used(const MapleCharacter& c) {
    return c.raid_week_id == maple_raid_week_now() ? c.raid_week_used : 0;
}
static int maple_raid_week_allowed(const MapleCharacter& c) {
    int extra = c.raid_week_id == maple_raid_week_now() ? c.raid_week_extra : 0;
    return MAPLE_RAID_WEEKLY_BASE_ATTEMPTS + extra;
}
static bool maple_raid_week_has_attempt(const MapleCharacter& c) {
    return maple_raid_week_used(c) < maple_raid_week_allowed(c);
}
// 不限突襲次數的玩家：次數用完也能開房／加入，但只有「這場領獎」打開且還有次數時，結算才會扣次數拿獎勵
static bool maple_raid_unlimited(dpp::snowflake uid) {
    const uint64_t u = (uint64_t)uid;
    return u == 1036953796007448606ULL
        || u == 457478323665240065ULL; // bot 擁有者（.env 的 NOTIFY_USER_ID）
}

// 陣營捐贈：每人每週限捐一次，2000 瘋幣 → 陣營（全服共用）+20 經驗；跟突襲首領同一套週次
static const int64_t MAPLE_FACTION_DONATE_COST = 2000;
static const int64_t MAPLE_FACTION_DONATE_EXP  = 20;
static void maple_faction_donate_week_reset_if_needed(MapleCharacter& c) {
    int64_t wk = maple_raid_week_now();
    if (c.faction_donate_week_id != wk) { c.faction_donate_week_id = wk; c.faction_donate_week_used = 0; }
}
static bool maple_faction_donate_used_this_week(const MapleCharacter& c) {
    return c.faction_donate_week_id == maple_raid_week_now() && c.faction_donate_week_used > 0;
}

struct MapleRaidBossDef {
    std::string key, name;
    int suggested_level;
    int64_t hp;
    bool hide_hp;             // true＝畫面上不顯示血量數字／進度%，只顯示戰鬥中／已擊敗
    int64_t exp;             // 結算時每人各自獲得（不分名額，全員都拿滿額）
    int64_t faction_exp;     // 結算時每個參戰者「所屬陣營」各自獲得的陣營經驗值（沒加入陣營的人這塊沒作用）
    int64_t coin_min, coin_max; // 結算時每人各自獨立擲一次
    std::vector<MapleWbDropEntry> drops; // 掉落表：每人各自獨立擲一次每一筆（沿用野外首領同一套結構）
    bool open;
    int  checkin_count = 1;   // 1＝輪流指定一人簽到；>=2＝每輪從隊伍隨機點名這麼多人，全部簽到才繼續
    bool guess_game    = false; // 每 MAPLE_RAID_GUESS_INTERVAL_SEC 有效秒指定一人猜數字，猜中次數決定接下來的傷害倍率
    int  min_level     = 0;   // 入場最低等級限制（開房／加入都要滿足，0＝無限制）
    // checkin_count==1 時，一般是輪流指定；checkin_random=true 改成每次隨機點1人（跟 checkin_count>=2 共用同一套點名機制，只是只點1人）
    bool checkin_random  = false;
    bool full_checkin12  = false; // 每 MAPLE_RAID_FULLCHECKIN_INTERVAL_SEC 有效秒，全隊每個人都要各自簽到才會繼續
    bool roulette_duel   = false; // 每 MAPLE_RAID_ROULETTE_INTERVAL_SEC 有效秒，隨機1人跟電腦玩俄羅斯輪盤（互動對決，對決期間暫停計時）
    std::string weak_element; // ""＝無屬性弱點／"fire"/"ice"/"lightning"/"holy"，給騎士附魔的首領克制加成用
    std::string image_url; // 本地檔案路徑（assets/raid/...），空＝暫無圖
};

// 猜數字：跟 !猜數字 同一套幾A幾B（4 個不重複數字），最多猜 10 次；10 次都沒猜中＝突襲失敗（不消耗次數）
static const int64_t MAPLE_RAID_GUESS_INTERVAL_SEC = 480; // 每 8 分鐘（有效討伐時間）
static const int     MAPLE_RAID_GUESS_MAX_TRIES = 10;
// 全員點名（full_checkin12）／俄羅斯輪盤對決（roulette_duel）的觸發間隔
static const int64_t MAPLE_RAID_FULLCHECKIN_INTERVAL_SEC = 720; // 每 12 分鐘
static const int64_t MAPLE_RAID_ROULETTE_INTERVAL_SEC    = 600; // 每 10 分鐘
static const int64_t MAPLE_RAID_ROULETTE_BUFF_SEC        = 300; // 贏了：全隊雙倍傷害維持 5 分鐘
static const int64_t MAPLE_RAID_ROULETTE_DEBUFF_SEC      = 480; // 對決中彈死亡的人：禁止輸出 8 分鐘
static const int     MAPLE_RAID_ROULETTE_WINNER_X10     = 50;  // 贏家本人：雙倍期間傷害 ×5
static const int     MAPLE_RAID_ROULETTE_HIT_PCT        = 3;   // 贏了：立刻對炎魔造成最大血量 3% 傷害
// 第 N 次猜中 → 接下來 8 分鐘的傷害倍率×10
static int maple_raid_guess_mult_x10(int tries) {
    static const int TABLE[] = {10, 100, 50, 30, 25, 20, 15, 10, 5, 5, 1};
    return (tries >= 1 && tries <= MAPLE_RAID_GUESS_MAX_TRIES) ? TABLE[tries] : 10;
}
static std::string maple_raid_mult_text(int mult_x10) {
    char buf[16];
    if (mult_x10 % 10 == 0) snprintf(buf, sizeof(buf), "%d", mult_x10 / 10);
    else                    snprintf(buf, sizeof(buf), "%.1f", mult_x10 / 10.0);
    return std::string("×") + buf;
}

static const std::vector<std::string> MAPLE_OFFHAND30_SET = {
    "oh_dart_30", "oh_dualblade_30", "oh_grimoire_30", "oh_bible_30", "oh_scope_30", "oh_shield_30",
};

// 殘暴炎魔「隨機母書」：所有技能母書（去重複），排除雷針、三飛閃、女神祝福（這三本另外有獨立掉落）
static const std::vector<std::string> MAPLE_FLAME_DEMON_RANDOM_BOOKS = [] {
    std::vector<std::string> out;
    for (auto& b : MAPLE_SKILL_BOOKS) {
        const std::string& k = b.base_item;
        if (k.empty() || k == "etc_book_lightning_needle" || k == "etc_book_triple" || k == "etc_book_god_blessing") continue;
        if (std::find(out.begin(), out.end(), k) == out.end()) out.push_back(k);
    }
    return out;
}();

static const std::vector<MapleRaidBossDef> MAPLE_RAID_BOSSES = {
    {"ice_wolf_king", "冰雪狼王", 50, 600000, false, 0, 20, 3000, 5000, {
        {600, {"mat_wolf_king_token"}},
        {200, MAPLE_WB_WPN_CURSE50_SET},
        {70,  {"wpn_wolf_fang"}},
        {100, {"necklace_wolf_fang"}},
        {50,  {"sc_necklace100"}},
        {30,  {"sc_necklace60"}},
        {10,  {"sc_necklace20"}},
        // 副武器（只有30等版本）：總機率 4%，組內魔導書／聖典各佔 10%（0.4%），其餘四種各佔 20%（0.8%）
        {8,   {"oh_dart_30"}},
        {8,   {"oh_dualblade_30"}},
        {4,   {"oh_grimoire_30"}},
        {4,   {"oh_bible_30"}},
        {8,   {"oh_scope_30"}},
        {8,   {"oh_shield_30"}},
    }, true, 1, false, 30}, // 入場需全員Lv30+
    // 西格諾斯：每 5 分鐘隨機點名 2 人簽到、每 8 分鐘指定 1 人猜數字決定增傷；結算只給經驗、不給瘋幣
    {"cygnus", "西格諾斯", 75, 5000000, false, 50000, 35, 0, 0, {
        {600, {"mat_empress_token"}},
        {100, {"ring_cygnus_oath"}},
        {200, MAPLE_WB_WPN_CURSE50_SET},
        {150, {"sc_ring60"}},
        {100, {"sc_ring_curse50"}},
        {50,  {"sc_ring_atk60"}},
        {10,  {"sc_ring_atk_curse50"}},
        {80,  MAPLE_OFFHAND30_SET},
        {40,  {"sc_wpn_purewhite70", "sc_equip_purewhite70"}},   // 純白 70%（武器／裝備隨機一張）
        {20,  {"sc_wpn_cleanwhite10", "sc_equip_cleanwhite10"}}, // 潔白 10%（武器／裝備隨機一張）
    }, true, 2, true, 40, false, false, false, "", "assets/raid/cygnus.png"}, // 入場需全員Lv40+
    // 殘暴炎魔：每人 80,000 經驗、陣營經驗 65、不給瘋幣；掉落表見下（每人各自獨立擲每一筆，千分比）。
    // 特殊機制：每5分鐘隨機點1人簽到、每12分鐘全員簽到、每10分鐘隨機1人跟炎魔玩俄羅斯輪盤（機制同時觸發時各自都要完成）
    // 輪盤：贏了→炎魔立刻扣最大血量3%、接下來5分鐘全隊傷害×2、贏家本人×5；
    //       中彈→那個人8分鐘無法輸出，按「呼叫 XXX 幫忙」換另一人重試（三人模式／沒其他人則不重試）；
    //       每場對決可以用一次「作弊！」（這一發改打炎魔，用完可以正常過）；隊伍有主教「復甦之光」時，整場突襲第一次中彈直接改判為獲勝。
    {"flame_demon", "殘暴炎魔", 120, 45000000, false, 80000, 65, 0, 0, {
        {600, {"mat_flame_demon_token"}},
        {50,  {"etc_book_god_blessing"}},
        {50,  {"etc_book_wrath15", "etc_book_wrath20", "etc_book_triple15"}},
        {25,  {"etc_book_lightning_needle", "etc_book_triple"}},
        {40,  MAPLE_FLAME_DEMON_RANDOM_BOOKS},                    // 隨機母書（雷針／三飛閃／女神祝福除外）4%
        {800, {"mat_flame_demon_coin"}, 1, 4},                    // 炎魔硬幣 80%，一次 1~4 個
        {100, {"mat_flame_demon_coin"}, 5, 8},                    // 炎魔硬幣 10%，一次 5~8 個（跟上一筆各自獨立擲）
        {100, {"sc_flame_orb"}},                                 // 炎珠 10%
        {80,  {"sc_wpn_cleanwhite10", "sc_equip_cleanwhite10"}}, // 潔白 10%（武器／裝備隨機一張）
        {20,  {"sc_curse_shield"}},                              // 詛咒保護卷
        {75,  {"potential_cube_adv"}},                           // 高級潛能方塊
        {150, {"arm_flame_demon_helmet"}},                       // 殘暴炎魔頭盔
        {30,  {"sc_helmet_curse30"}},                            // 頭盔主屬性詛咒卷軸 30%
        {1,   {"arm_chaos_flame_demon_helmet"}},                 // 混沌炎魔頭盔 0.1%
    }, false, 1, false, 70, true, true, true, "", "assets/raid/flame_demon.png"}, // 入場需全員Lv70+；open=false，由 MAPLE_FLAME_DEMON_OPEN_AT（12/15 08:00）自動開放，開放前列表顯示開放時間
};

// 首領目前是否開放：設定裡 open=true，或已經到了預定的自動開放時間
// 殘暴炎魔：2026/12/15（週二）早上 08:00（UTC+8）每週更新時自動開放 = 2026-12-15 00:00 UTC
static const time_t MAPLE_FLAME_DEMON_OPEN_AT = 1797292800;
// 預定自動開放時間（沒有排程＝0）
static time_t maple_raid_boss_open_at(const MapleRaidBossDef& b) {
    if (b.key == "flame_demon") return MAPLE_FLAME_DEMON_OPEN_AT;
    return 0;
}
static bool maple_raid_boss_open(const MapleRaidBossDef& b) {
    if (b.open) return true;
    time_t at = maple_raid_boss_open_at(b);
    return at > 0 && time(nullptr) >= at;
}
static const MapleRaidBossDef* maple_find_raid_boss(const std::string& key) {
    for (auto& b : MAPLE_RAID_BOSSES) if (b.key == key) return &b;
    return nullptr;
}
static MapleRaidRoom* maple_find_raid_room(const std::string& room_id) {
    auto it = maple_raid_rooms.find(room_id);
    return it == maple_raid_rooms.end() ? nullptr : &it->second;
}
static bool maple_raid_room_has_member(const MapleRaidRoom& room, dpp::snowflake uid) {
    for (auto& m : room.members) if (m.uid == uid) return true;
    return false;
}
static bool maple_raid_room_is_leader(const MapleRaidRoom& room, dpp::snowflake uid) {
    return room.leader_uid == uid;
}
// 三人模式：房間上限3人（假人也佔1格），輪盤對決只有一輪。目前只開放給殘暴炎魔
static const int MAPLE_RAID_TRIO_MAX_MEMBERS = 3;
static bool maple_raid_boss_has_trio(const std::string& boss_key) { return boss_key == "flame_demon"; }
// 房間總格數（含假人那一格）
static int maple_raid_room_cap(const MapleRaidRoom& room) {
    return room.trio_mode ? MAPLE_RAID_TRIO_MAX_MEMBERS : MAPLE_RAID_ROOM_MAX_MEMBERS;
}
// 這間房間首領的實際血量：三人模式減半
static int64_t maple_raid_room_hp(const MapleRaidRoom& room, const MapleRaidBossDef* boss) {
    if (!boss) return 0;
    return room.trio_mode ? boss->hp / 2 : boss->hp;
}

// 假人夥伴在突襲房間裡提供的團隊buff虛擬數值：速度激發／天使祝福／魔防消除／激勵給滿級；會心之眼／最終極速／抗擊地獄給一半等級（跟冒險租借一樣）
// （祈禱租借只有冒險經驗加成、飄雪結晶只在冒險生效，兩者都不會在突襲提供團隊buff）。呼叫前必須持有 data_mutex
static bool g_raid_companion_buff_off = false; // 暫時關掉假人的團隊buff（算「假人buff貢獻多少」用；DPS照算）
static double maple_raid_companion_skill_value_locked(const MapleRaidRoom& room, const std::string& skill_key) {
    if (!room.has_companion || g_raid_companion_buff_off) return 0.0;
    const bool full_lvl = skill_key == "haste" || skill_key == "angel_blessing" || skill_key == "knight_magic_break"
                       || skill_key == "crusader_encourage";
    const bool half_lvl = skill_key == "xbow_ranger4_crit" || skill_key == "xbow_ranger4_speed"
                       || skill_key == "il_wizard4_resist_hell";
    if (!full_lvl && !half_lvl) return 0.0;
    auto it = maple_data.find(room.leader_uid);
    if (it == maple_data.end()) return 0.0;
    const MapleCompanionBuffDef* b = maple_companion_active(it->second);
    if (!b || b->key != skill_key) return 0.0;
    // 會心之眼／最終極速／抗擊地獄：跟冒險租借一樣只給一半等級（會心之眼5級、最終極速2級＝隊友+1階、抗擊地獄2.5級）
    if (half_lvl) {
        if (skill_key == "xbow_ranger4_crit")  return std::max(0.0, maple_companion_crit_eye_override(it->second));
        if (skill_key == "xbow_ranger4_speed") return maple_companion_fv_override(it->second);
        return maple_companion_resist_hell_override(it->second);
    }
    const MapleSkillDef* sd = maple_find_skill(skill_key);
    return (sd && !sd->values.empty()) ? sd->values.back() : 0.0;
}
// 隊伍（房間所有成員，含假人夥伴）裡，某個 buff 技能的最高數值；呼叫前必須持有 data_mutex
static double maple_raid_team_skill_max_locked(const MapleRaidRoom& room, const std::string& skill_key) {
    double best = maple_raid_companion_skill_value_locked(room, skill_key);
    for (auto& m : room.members) {
        auto it = maple_data.find(m.uid);
        if (it == maple_data.end()) continue;
        double v = maple_buff_value(it->second, skill_key);
        if (v > best) best = v;
    }
    return best;
}
// 「會心之眼」系列隊伍最高等級：不同職業各自的同名技能(見 maple_crit_eye_skill_keys)取最高
static double maple_raid_team_crit_eye_max_locked(const MapleRaidRoom& room) {
    double best = 0.0;
    for (auto& k : maple_crit_eye_skill_keys()) best = std::max(best, maple_raid_team_skill_max_locked(room, k));
    return best;
}
// 聖靈祈禱：隊伍裡每個人各自算出的數值（智力×等級%），取最高的那個
static double maple_raid_team_grace_max_locked(const MapleRaidRoom& room) {
    double best = 0.0;
    for (auto& m : room.members) {
        auto it = maple_data.find(m.uid);
        if (it == maple_data.end()) continue;
        best = std::max(best, maple_grace_prayer_value(it->second));
    }
    return best;
}
// 單一成員在這個房間隊伍加成下的 DPS（速度激發／詛咒術／天使祝福取隊伍最高）；呼叫前必須持有 data_mutex
static double maple_raid_member_dps_locked(const MapleCharacter& c, const MapleRaidRoom& room) {
    const MapleRaidBossDef* boss = maple_find_raid_boss(room.boss_key);
    double team_haste   = maple_raid_team_skill_max_locked(room, "haste");
    double team_curse_a = maple_raid_team_skill_max_locked(room, "curse_assassin");
    double team_curse_b = maple_raid_team_skill_max_locked(room, "curse_bandit");
    double team_angel   = maple_raid_team_skill_max_locked(room, "angel_blessing");
    double team_encourage = maple_raid_team_skill_max_locked(room, "crusader_encourage");
    double team_prayer    = maple_raid_team_skill_max_locked(room, "bishop_prayer");
    double team_magic_break = maple_raid_team_skill_max_locked(room, "knight_magic_break");
    double team_crit_eye = maple_raid_team_crit_eye_max_locked(room);
    double team_fv       = maple_raid_team_skill_max_locked(room, "xbow_ranger4_speed");
    double team_resist_hell = maple_raid_team_skill_max_locked(room, "il_wizard4_resist_hell");
    double team_grace    = maple_raid_team_grace_max_locked(room);
    bool   team_rain_weak = maple_raid_team_skill_max_locked(room, "dagger_kid4_rain") > 0;

    // 天怒（主教四轉）：機制型固定傷害，不受攻擊力/爆擊/防禦/首領傷害加成影響，直接扣「首領最大HP」的固定%；
    // 但還是會受等差懲罰影響（等級落差過大時，固定傷害本身也打折）
    if (c.adv_atk_skill == "bishop4_wrath" && boss) {
        double pct = maple_buff_value(c, "bishop4_wrath") / 1000.0 * maple_underlevel_mult(c.level, boss->suggested_level);
        if (pct > 0) {
            double dps = (double)maple_raid_room_hp(room, boss) * pct / 100.0 / maple_eff_atk_interval(c, team_haste, team_fv);
            double time_bonus = maple_buff_value(c, "strong_berserker") + maple_buff_value(c, "strong_page")
                               + maple_buff_value(c, "disguise_brawler");
            if (time_bonus > 0) dps /= (1.0 - std::min(70.0, time_bonus) / 100.0);
            return dps;
        }
    }

    // 刺客／俠盜的詛咒術視為同一個技能，不疊加，全隊只取最高
    double boss_dmg_bonus = std::max({maple_buff_value(c, "curse_assassin"), maple_buff_value(c, "curse_bandit"),
                                      team_curse_a, team_curse_b})
                           + std::max(maple_buff_value(c, "crusader_encourage"), team_encourage)
                           + std::max(maple_buff_value(c, "bishop_prayer"),      team_prayer)
                           + maple_buff_value(c, "mana_resist_ice")
                           + maple_buff_value(c, "crusader4_descent") // 英雄降臨：自己的首領傷害加成，不與隊友共享
                           + maple_skill_level(c, "xbow_ranger4_speed") * 6.0 // 最終極速：自己的首領傷害+6%/級（滿級+30%），不與隊友共享
                           + maple_skill_level(c, "ranger4_reload") * 2.0 // 換彈加速：自己的首領傷害+2%/級（滿級+20%），不與隊友共享
                           + std::max(maple_grace_prayer_value(c), team_grace) // 聖靈祈禱：施放者智力×等級%，全隊取算出來最高的那個
                           + maple_skill_level(c, "dart_kid4_invis") * 2.0 // 無形標：自己的首領傷害+2%/級（滿級+10%），不與隊友共享
                           + (room.shield_buff_active ? 10.0 : 0.0) // 聖盾護鎧：跳過簽到後到下次真正簽到完成前，全隊+10%
                           + maple_knight_enchant_boss_bonus_pct(c, boss ? boss->weak_element : std::string(), team_resist_hell) // 騎士附魔：首領有對應屬性弱點時+5%/級，抗擊地獄會把結果拉近1.5
                           + maple_il_wizard_boss_weak_bonus_pct(c, boss ? boss->weak_element : std::string(), team_resist_hell) // 元素魔導士：打中弱點屬性直接吃滿+50%，抗擊地獄同樣會拉近1.5
                           + maple_pot_total(c, POT_BOSS_DMG); // 潛能「BOSS傷害」
    // 魔防消除：法師系隊友吃得到，騎士本人（見習騎士／騎士線）也吃得到自己的這份首領傷害加成
    if (maple_base_job(c) == "mage" || maple_tier2_base_job(c) == "page") boss_dmg_bonus += team_magic_break;
    double ul_mult = boss ? maple_underlevel_mult(c.level, boss->suggested_level) : 1.0;
    double crit_mult2 = maple_crit_avg_mult(c, team_angel, team_crit_eye);
    double dm_extra_min = 0.0, dm_extra_max = 0.0;
    maple_deathmark_extra_dmg(c, team_angel, 0, team_encourage, dm_extra_min, dm_extra_max); // 閃。索命：boss限定的額外一下
    double poison_extra_min = 0.0, poison_extra_max = 0.0;
    maple_poison_extra_dmg(c, team_angel, 0, team_encourage, team_rain_weak, poison_extra_min, poison_extra_max); // 飛毒殺/飛毒殺+：額外一下毒傷害
    double fu_extra_min = 0.0, fu_extra_max = 0.0;
    maple_followup_extra_dmg(c, team_angel, 0, team_encourage, crit_mult2 - 1.0, fu_extra_min, fu_extra_max); // 補刀：額外一下不吃爆擊
    double main_avg = maple_atk_power_avg(c, team_angel, 0, team_encourage, team_crit_eye);
    if (maple_viper_main_atk_is_poison(c)) // 淬毒生效中的致命暗殺：額外吃毒藥瓶/毒雨加成
        main_avg *= 1.0 + maple_viper_poison_mult_pct(c, team_rain_weak) / 100.0;
    double avg_dmg = std::max(1.0, (main_avg
                                   + (dm_extra_min + dm_extra_max) / 2.0 + (poison_extra_min + poison_extra_max) / 2.0
                                   + (fu_extra_min + fu_extra_max) / 2.0)
                                  * crit_mult2
                                  * (1.0 + boss_dmg_bonus / 100.0) * ul_mult);
    int interval = maple_eff_atk_interval(c, team_haste, team_fv);
    double dps = avg_dmg / interval;
    // 遇強則強／續能激發：討伐所需時間縮短，換算成等比例的 DPS 加成（跟野外首領那邊的算法一致）
    double time_bonus = maple_buff_value(c, "strong_berserker") + maple_buff_value(c, "strong_page")
                       + maple_buff_value(c, "disguise_brawler");
    if (time_bonus > 0) dps /= (1.0 - std::min(70.0, time_bonus) / 100.0);
    return dps;
}
// 假人夥伴頂替位置時提供的DPS：房間內其他真人隊員裡最低DPS的80%；沒有真人隊員就是0。呼叫前必須持有 data_mutex
static double maple_raid_companion_dps_locked(const MapleRaidRoom& room) {
    if (!room.has_companion) return 0.0;
    auto lit = maple_data.find(room.leader_uid);
    if (lit == maple_data.end() || !maple_companion_active(lit->second)) return 0.0; // 租約到期＝假人沒上工
    double min_dps = -1.0;
    for (auto& m : room.members) {
        auto it = maple_data.find(m.uid);
        if (it == maple_data.end()) continue;
        double dps = maple_raid_member_dps_locked(it->second, room);
        if (min_dps < 0.0 || dps < min_dps) min_dps = dps;
    }
    return min_dps > 0.0 ? min_dps * 0.8 : 0.0;
}
// 整個房間目前鎖定的隊伍總 DPS（含假人夥伴）；呼叫前必須持有 data_mutex
static double maple_raid_team_total_dps_locked(const MapleRaidRoom& room) {
    double total = maple_raid_companion_dps_locked(room);
    for (auto& m : room.members) {
        auto it = maple_data.find(m.uid);
        if (it != maple_data.end()) total += maple_raid_member_dps_locked(it->second, room);
    }
    return total;
}

// 突襲首領的團隊增益技能（全隊取最高的那幾個）
struct MapleRaidTeamBuffDef { const char* key; const char* name; };
static const MapleRaidTeamBuffDef MAPLE_RAID_TEAM_BUFFS[] = {
    {"haste", "速度激發"}, {"curse_assassin", "詛咒術"}, {"curse_bandit", "詛咒術"},
    {"angel_blessing", "天使祝福"}, {"crusader_encourage", "激勵"}, {"bishop_prayer", "祈禱"},
    {"knight_magic_break", "魔防消除"},
    {"xbow_ranger4_crit", "會心之眼"}, {"ranger4_crit", "會心之眼"}, {"xbow_ranger4_speed", "最終極速"}, // 兩個職業線各自一份同名同效果，取隊伍最高
};
// 某位隊員提供的團隊增益，以及每個增益帶來的額外隊伍 DPS（暫時把他這個技能歸零重算整隊，差值就是貢獻）。
// 隊上有人點了一樣高的同一個增益時差值會是 0，這時改算「假設只有他有這個增益」的加成，並標記為重複。
// 呼叫前必須持有 data_mutex
struct MapleRaidBuffContrib { std::string name; double extra; bool dup; };
static std::vector<MapleRaidBuffContrib> maple_raid_member_buff_contrib_locked(const MapleRaidRoom& room, dpp::snowflake uid) {
    std::vector<MapleRaidBuffContrib> out;
    auto it = maple_data.find(uid);
    if (it == maple_data.end()) return out;
    double full = maple_raid_team_total_dps_locked(room);
    for (auto& b : MAPLE_RAID_TEAM_BUFFS) {
        auto sit = it->second.skill_levels.find(b.key);
        if (sit == it->second.skill_levels.end() || sit->second <= 0) continue;
        int saved = sit->second;
        sit->second = 0;
        double without = maple_raid_team_total_dps_locked(room);
        sit->second = saved;
        double extra = full - without;
        if (extra >= 0.05) { out.push_back({b.name, extra, false}); continue; }
        // 重複：暫時把其他隊員同名增益（例如兩種詛咒術）都歸零，算只有他有時的加成
        std::vector<std::pair<int*, int>> restore;
        for (auto& m : room.members) {
            if (m.uid == uid) continue;
            auto mit = maple_data.find(m.uid);
            if (mit == maple_data.end()) continue;
            for (auto& b2 : MAPLE_RAID_TEAM_BUFFS) {
                if (std::string(b2.name) != b.name) continue;
                auto s2 = mit->second.skill_levels.find(b2.key);
                if (s2 != mit->second.skill_levels.end() && s2->second > 0) {
                    restore.push_back({&s2->second, s2->second});
                    s2->second = 0;
                }
            }
        }
        double alone_with = maple_raid_team_total_dps_locked(room);
        sit->second = 0;
        double alone_without = maple_raid_team_total_dps_locked(room);
        sit->second = saved;
        for (auto& [ptr, v] : restore) *ptr = v;
        out.push_back({b.name, alone_with - alone_without, true});
    }
    return out;
}
// 假人夥伴的團隊buff帶來多少隊伍DPS：暫時關掉假人buff重算整隊，差值就是貢獻；
// 跟隊員重複（差值 0）時，改算「假設隊員都沒有這個buff、只有假人有」的加成並標記重複。
// 回傳 extra < 0 代表這個buff在突襲不生效（例如祈禱、飄雪結晶只在冒險有用）。呼叫前必須持有 data_mutex
static MapleRaidBuffContrib maple_raid_companion_buff_contrib_locked(const MapleRaidRoom& room) {
    MapleRaidBuffContrib out{"", -1.0, false};
    auto lit = maple_data.find(room.leader_uid);
    if (!room.has_companion || lit == maple_data.end()) return out;
    const MapleCompanionBuffDef* b = maple_companion_active(lit->second);
    if (!b) return out;
    out.name = b->name;
    double full = maple_raid_team_total_dps_locked(room);
    g_raid_companion_buff_off = true;
    double without = maple_raid_team_total_dps_locked(room);
    g_raid_companion_buff_off = false;
    if (full - without >= 0.05) { out.extra = full - without; return out; }
    // 可能是重複：暫時把隊員同一個技能歸零再算一次
    std::vector<std::pair<int*, int>> restore;
    for (auto& m : room.members) {
        auto mit = maple_data.find(m.uid);
        if (mit == maple_data.end()) continue;
        auto sk = mit->second.skill_levels.find(b->key);
        if (sk != mit->second.skill_levels.end() && sk->second > 0) { restore.push_back({&sk->second, sk->second}); sk->second = 0; }
    }
    double alone_with = maple_raid_team_total_dps_locked(room);
    g_raid_companion_buff_off = true;
    double alone_without = maple_raid_team_total_dps_locked(room);
    g_raid_companion_buff_off = false;
    for (auto& [ptr, v] : restore) *ptr = v;
    if (alone_with - alone_without >= 0.05) { out.extra = alone_with - alone_without; out.dup = true; }
    return out;
}
// room.dmg_disabled_uids（輪盤對決兩次都輸被禁止輸出的最多2人）目前合計的 DPS×100；呼叫前必須持有 data_mutex
static int64_t maple_raid_disabled_dps_x100_locked(const MapleRaidRoom& room) {
    int64_t total = 0;
    for (auto uid : room.dmg_disabled_uids) {
        auto it = maple_data.find(uid);
        if (it != maple_data.end()) total += (int64_t)llround(maple_raid_member_dps_locked(it->second, room) * 100.0);
    }
    return total;
}
// ─── 俄羅斯輪盤對決（roulette_duel 首領專用）：規則跟 !輪盤 同一套，6發1顆子彈 ──────────
// 開始一場對決（第一次，或輸了换人重試）。呼叫前必須持有 data_mutex。
static void maple_raid_rd_start_locked(MapleRaidRoom& room, dpp::snowflake who, bool is_retry) {
    std::mt19937& rng = maple_wb_rng();
    room.rd_active = true;
    room.rd_uid = who;
    room.rd_is_retry = is_retry;
    room.rd_bullet_chamber = std::uniform_int_distribution<int>(1, 6)(rng);
    room.rd_current_chamber = 1;
    room.rd_chamber5_shooter = 0;
    room.rd_chamber5_by_computer = false;
    room.rd_player_turn = true;
    room.rd_shots_this_turn = 0;
    room.rd_cheat_used = false;
    room.rd_log.clear();
}
// 隊伍裡有沒有人學了主教「復甦之光」（bishop4_revive）。呼叫前必須持有 data_mutex
static bool maple_raid_team_has_revive_locked(const MapleRaidRoom& room) {
    for (auto& m : room.members) {
        auto it = maple_data.find(m.uid);
        if (it != maple_data.end() && maple_skill_level(it->second, "bishop4_revive") >= 1) return true;
    }
    return false;
}
enum MapleRdFireResult { RD_SAFE, RD_PLAYER_HIT, RD_FORCED_PASS };
// 玩家開一槍。呼叫前必須持有 data_mutex，且必須是 rd_player_turn==true 時才能呼叫。
static MapleRdFireResult maple_raid_rd_player_fire_locked(MapleRaidRoom& room) {
    if (room.rd_current_chamber == 6 && room.rd_chamber5_shooter == room.rd_uid) {
        return RD_FORCED_PASS; // 自己開了第5發存活，規則上不能自己開第6發
    }
    bool hit = (room.rd_current_chamber == room.rd_bullet_chamber);
    room.rd_shots_this_turn++;
    if (hit) {
        room.rd_log.push_back("💥 你開了第 " + std::to_string(room.rd_current_chamber) + " 發，中彈了！");
        return RD_PLAYER_HIT;
    }
    room.rd_log.push_back("✅ 你開了第 " + std::to_string(room.rd_current_chamber) + " 發，安全");
    if (room.rd_current_chamber == 5) room.rd_chamber5_shooter = room.rd_uid;
    room.rd_current_chamber++;
    return RD_SAFE;
}
// 炎魔的回合：固定只開1槍就換回玩家（除非被「自己開第5發存活不能開第6發」的規則擋住，強制過）。
// 呼叫前必須持有 data_mutex。回傳 true＝炎魔中彈了（玩家贏了這場對決）。
static bool maple_raid_rd_computer_turn_locked(MapleRaidRoom& room) {
    if (room.rd_current_chamber == 6 && room.rd_chamber5_by_computer) {
        room.rd_log.push_back("⏭️ 炎魔剛才開了第5發活下來，這發規則上不能自己開，強制換你");
    } else {
        bool hit = (room.rd_current_chamber == room.rd_bullet_chamber);
        if (hit) {
            room.rd_log.push_back("💥 炎魔開了第 " + std::to_string(room.rd_current_chamber) + " 發，中彈了！");
            return true;
        }
        room.rd_log.push_back("✅ 炎魔開了第 " + std::to_string(room.rd_current_chamber) + " 發，安全，換你");
        if (room.rd_current_chamber == 5) room.rd_chamber5_by_computer = true;
        room.rd_current_chamber++;
    }
    room.rd_player_turn = true;
    room.rd_shots_this_turn = 0;
    return false;
}
// 輪盤對決獲勝：全隊傷害×2、贏家本人×5（同樣時間），並立刻對炎魔造成最大血量 3% 傷害，結束整個輪盤關卡。
// how＝獲勝方式的說明（記錄用）。呼叫前必須持有 data_mutex。
static void maple_raid_rd_apply_win_locked(MapleRaidRoom& room, const std::string& how) {
    room.dmg_mult_x10 = 20;
    room.dmg_mult_until_secs = room.accum_secs + MAPLE_RAID_ROULETTE_BUFF_SEC;
    room.dmg_winner_uid = room.rd_uid;
    room.rd_call_uid = 0;
    const MapleRaidBossDef* boss = maple_find_raid_boss(room.boss_key);
    int64_t hit = boss ? maple_raid_room_hp(room, boss) * MAPLE_RAID_ROULETTE_HIT_PCT / 100 : 0;
    room.accum_dmg += (double)hit;
    std::string tag = "<@" + std::to_string((uint64_t)room.rd_uid) + ">";
    room.rd_log.push_back("🏆 " + tag + " 贏了！" + how + "炎魔受到 " + std::to_string(hit) + " 傷害（最大血量 "
                          + std::to_string(MAPLE_RAID_ROULETTE_HIT_PCT) + "%）");
    room.roulette_note = "🔫 " + tag + " 跟炎魔對決獲勝！" + how + "炎魔受到 **" + std::to_string(hit) + "** 傷害（"
                        + std::to_string(MAPLE_RAID_ROULETTE_HIT_PCT) + "%），接下來 "
                        + std::to_string(MAPLE_RAID_ROULETTE_BUFF_SEC / 60) + " 分鐘全隊傷害 ×2、" + tag + " 本人傷害 ×5";
    room.rd_active = false;
}
// 玩家自願過、或被規則強制過：換炎魔開槍。炎魔中彈＝玩家獲勝。呼叫前必須持有 data_mutex。
static void maple_raid_rd_end_player_turn_locked(MapleRaidRoom& room) {
    room.rd_player_turn = false;
    if (maple_raid_rd_computer_turn_locked(room)) maple_raid_rd_apply_win_locked(room, "炎魔被自己的子彈打中，");
}
// 作弊！（每場對決一次）：你忽然對炎魔射了一槍——這一發改打炎魔。有子彈＝炎魔中彈、你直接獲勝；
// 沒子彈＝這發算你開過了（彈倉往下一發），之後可以正常選擇「過」或繼續開。
// 自己開了第5發存活、規則上不能開第6發時不能用（那時只能過）。呼叫前必須持有 data_mutex。回傳是否成功使用。
static bool maple_raid_rd_can_cheat(const MapleRaidRoom& room) {
    return room.rd_active && room.rd_call_uid == 0 && room.rd_player_turn && !room.rd_cheat_used
        && !(room.rd_current_chamber == 6 && room.rd_chamber5_shooter == room.rd_uid);
}
static bool maple_raid_rd_cheat_locked(MapleRaidRoom& room) {
    if (!maple_raid_rd_can_cheat(room)) return false;
    room.rd_cheat_used = true;
    room.rd_shots_this_turn++;
    std::string n = std::to_string(room.rd_current_chamber);
    if (room.rd_current_chamber == room.rd_bullet_chamber) {
        room.rd_log.push_back("🃏 你忽然對炎魔射了一槍！（這槍換炎魔吃）第 " + n + " 發正中炎魔！");
        maple_raid_rd_apply_win_locked(room, "作弊那一槍打中炎魔，");
        return true;
    }
    room.rd_log.push_back("🃏 你忽然對炎魔射了一槍！（這槍換炎魔吃）第 " + n + " 發是空的，可以選擇過或繼續開");
    if (room.rd_current_chamber == 5) room.rd_chamber5_shooter = room.rd_uid;
    room.rd_current_chamber++;
    return true;
}
// 把某人加進「禁止輸出」名單，從現在起算 MAPLE_RAID_ROULETTE_DEBUFF_SEC（8分鐘）。呼叫前必須持有 data_mutex
static void maple_raid_rd_disable_locked(MapleRaidRoom& room, dpp::snowflake who) {
    if (room.dmg_disabled_until_secs <= room.accum_secs) room.dmg_disabled_uids.clear(); // 上一次的已經過期
    if (std::find(room.dmg_disabled_uids.begin(), room.dmg_disabled_uids.end(), who) == room.dmg_disabled_uids.end())
        room.dmg_disabled_uids.push_back(who);
    room.dmg_disabled_until_secs = room.accum_secs + MAPLE_RAID_ROULETTE_DEBUFF_SEC;
}
// 玩家中彈輸了這場對決：中彈的人一律 8 分鐘無法輸出。
// 第一次輸、還有其他隊友的話：先顯示炎魔獲勝，抽好下一位（rd_call_uid），等玩家按「呼叫 XXX 幫忙」才開始重試；
// 重試也輸、或沒人可重試：整個輪盤關卡結束。呼叫前必須持有 data_mutex。
static void maple_raid_rd_handle_player_loss_locked(MapleRaidRoom& room) {
    std::string mins = std::to_string(MAPLE_RAID_ROULETTE_DEBUFF_SEC / 60);
    std::string tag = "<@" + std::to_string((uint64_t)room.rd_uid) + ">";
    // 復甦之光（主教四轉）：整場突襲第一次中彈直接改判為獲勝
    if (!room.revive_used && maple_raid_team_has_revive_locked(room)) {
        room.revive_used = true;
        room.rd_log.push_back("✨ 復甦之光發動！" + tag + " 中彈後被聖光救回，這場改判為獲勝");
        maple_raid_rd_apply_win_locked(room, "（✨ 復甦之光：中彈改判獲勝）");
        return;
    }
    maple_raid_rd_disable_locked(room, room.rd_uid);
    room.rd_log.push_back("💀 炎魔贏了！" + tag + " 中彈倒下，接下來 " + mins + " 分鐘無法輸出");
    if (!room.rd_is_retry) {
        std::vector<dpp::snowflake> pool2;
        // 三人模式只有一輪：輸了不換人重試，直接由輸的人承擔
        if (!room.trio_mode)
            for (auto& m : room.members) if (m.uid != room.rd_first_uid) pool2.push_back(m.uid);
        if (pool2.empty()) {
            room.roulette_note = "💀 炎魔贏了！" + tag + " 中彈，"
                                + std::string(room.trio_mode ? "三人模式只有一輪" : "沒有其他隊友可以重試") + "，接下來 "
                                + mins + " 分鐘無法輸出";
            room.rd_active = false;
        } else {
            std::mt19937& rng = maple_wb_rng();
            room.rd_call_uid = pool2[std::uniform_int_distribution<int>(0, (int)pool2.size() - 1)(rng)];
            room.rd_player_turn = false;
            room.roulette_note = "💀 炎魔贏了！" + tag + " 中彈，接下來 " + mins + " 分鐘無法輸出";
        }
    } else {
        std::string tag1 = "<@" + std::to_string((uint64_t)room.rd_first_uid) + ">";
        room.roulette_note = "💀 炎魔又贏了！" + tag1 + " 和 " + tag + " 都中彈，兩人接下來 " + mins + " 分鐘無法輸出";
        room.rd_active = false;
    }
}
// 按下「呼叫 XXX 幫忙」：開始第二場（重試）。呼叫前必須持有 data_mutex。回傳是否真的開始了
static bool maple_raid_rd_call_next_locked(MapleRaidRoom& room) {
    if (!room.rd_active || room.rd_call_uid == 0) return false;
    dpp::snowflake p2 = room.rd_call_uid;
    room.rd_call_uid = 0;
    maple_raid_rd_start_locked(room, p2, true);
    return true;
}
// 目前每秒對首領造成的傷害（依 accum_secs 當下的 buff/debuff 狀態）：
// (全隊DPS − 禁止輸出的人) × 倍率，再加上輪盤贏家本人從 ×2 補到 ×5 的部分。呼叫前必須持有 data_mutex
static double maple_raid_dmg_per_sec_locked(const MapleRaidRoom& room) {
    bool debuff_active_now = !room.dmg_disabled_uids.empty() && room.dmg_disabled_until_secs > room.accum_secs;
    int64_t effective_dps_x100 = room.team_dps_x100;
    if (debuff_active_now) {
        effective_dps_x100 -= maple_raid_disabled_dps_x100_locked(room);
        if (effective_dps_x100 < 0) effective_dps_x100 = 0;
    }
    double rate = (effective_dps_x100 / 100.0) * (room.dmg_mult_x10 / 10.0);
    if (room.dmg_winner_uid != 0 && room.dmg_mult_until_secs > room.accum_secs && room.dmg_mult_x10 < MAPLE_RAID_ROULETTE_WINNER_X10) {
        bool winner_disabled = debuff_active_now &&
            std::find(room.dmg_disabled_uids.begin(), room.dmg_disabled_uids.end(), room.dmg_winner_uid) != room.dmg_disabled_uids.end();
        auto it = maple_data.find(room.dmg_winner_uid);
        if (!winner_disabled && it != maple_data.end())
            rate += maple_raid_member_dps_locked(it->second, room) * ((MAPLE_RAID_ROULETTE_WINNER_X10 - room.dmg_mult_x10) / 10.0);
    }
    return rate;
}

// 目前「有效討伐秒數」：暫停中就是凍結的 accum_secs；跑動中則是 accum_secs + 距離上次恢復的時間，
// 但超過下一個關卡點時會自動卡住（要簽到/等效果到期才能繼續），呼叫前必須持有 data_mutex
// 下一個會自動暫停／處理效果的有效秒數：5分鐘簽到點、猜數字點、12分鐘全員點名點、10分鐘輪盤點、
// 雙倍傷害／禁止輸出的到期點，取最早的那個
static int64_t maple_raid_next_checkpoint(const MapleRaidRoom& room, const MapleRaidBossDef* boss) {
    int64_t cp = ((room.accum_secs / MAPLE_RAID_CHECKIN_INTERVAL_SEC) + 1) * MAPLE_RAID_CHECKIN_INTERVAL_SEC;
    if (boss && boss->guess_game && room.next_guess_secs > room.accum_secs) cp = std::min(cp, room.next_guess_secs);
    if (boss && boss->full_checkin12) {
        int64_t fc = ((room.accum_secs / MAPLE_RAID_FULLCHECKIN_INTERVAL_SEC) + 1) * MAPLE_RAID_FULLCHECKIN_INTERVAL_SEC;
        cp = std::min(cp, fc);
    }
    if (boss && boss->roulette_duel) {
        int64_t rc = ((room.accum_secs / MAPLE_RAID_ROULETTE_INTERVAL_SEC) + 1) * MAPLE_RAID_ROULETTE_INTERVAL_SEC;
        cp = std::min(cp, rc);
    }
    if (room.dmg_mult_until_secs > room.accum_secs) cp = std::min(cp, room.dmg_mult_until_secs);
    if (room.dmg_disabled_until_secs > room.accum_secs) cp = std::min(cp, room.dmg_disabled_until_secs);
    return cp;
}
// 跑到暫停點：把這段傷害併進 accum_dmg、依首領設定開啟點名簽到／猜數字／全員點名／輪盤對決，
// 沒有任何關卡需要等的話（例如單純只是輪盤對決自動結算完、或buff/debuff到期）就直接繼續跑，不用暫停。
// 呼叫前必須持有 data_mutex
static void maple_raid_reach_checkpoint_locked(MapleRaidRoom& room, const MapleRaidBossDef* boss, int64_t cp, time_t now) {
    // 這段期間的「禁止輸出」是不是生效中，依這段開始當下（也就是上一個 checkpoint）的狀態決定
    room.accum_dmg += (cp - room.accum_secs) * maple_raid_dmg_per_sec_locked(room);
    room.accum_secs = cp; // 卡在暫停點，多出來的時間不算
    room.resume_at  = 0;
    if (boss && boss->hp > 0 && room.accum_dmg >= maple_raid_room_hp(room, boss)) return; // 已經打死了，不用再處理關卡

    // buff／debuff 到期收回（要在開新的關卡之前處理，避免跟同一刻新骰到的效果混在一起）
    if (room.dmg_mult_until_secs > 0 && cp >= room.dmg_mult_until_secs) {
        room.dmg_mult_x10 = 10;
        room.dmg_mult_until_secs = -1;
        room.dmg_winner_uid = 0;
    }
    if (room.dmg_disabled_until_secs > 0 && cp >= room.dmg_disabled_until_secs) {
        room.dmg_disabled_uids.clear();
        room.dmg_disabled_until_secs = -1;
    }

    std::mt19937& rng = maple_wb_rng();
    bool gate_opened = false; // 是否開了需要玩家互動才能繼續的關卡（簽到／猜數字）
    if (boss && cp % MAPLE_RAID_CHECKIN_INTERVAL_SEC == 0) {
        // 聖盾護鎧（主教四轉）：隊伍裡這個技能的最高等級＝可以跳過的次數上限(1~3)，用掉之前每次簽到都直接跳過
        int shield_cap = 0;
        for (auto& m : room.members) {
            auto it = maple_data.find(m.uid);
            if (it != maple_data.end()) shield_cap = std::max(shield_cap, maple_skill_level(it->second, "bishop4_shield"));
        }
        if (room.shield_skips_used < shield_cap) {
            room.shield_skips_used++;
            room.shield_buff_active = true; // 跳過這次，直到下次「真正」簽到完成前全隊+10%
        } else if (boss->checkin_count >= 2) {
            std::vector<dpp::snowflake> pool;
            for (auto& m : room.members) pool.push_back(m.uid);
            std::shuffle(pool.begin(), pool.end(), rng);
            if ((int)pool.size() > boss->checkin_count) pool.resize(boss->checkin_count);
            room.checkin_pending = pool;
            gate_opened = true;
        } else if (boss->checkin_count == 1 && boss->checkin_random) {
            if (!room.members.empty()) {
                auto& picked = room.members[std::uniform_int_distribution<int>(0, (int)room.members.size() - 1)(rng)];
                room.checkin_pending = {picked.uid};
            }
            gate_opened = true;
        } else if (boss->checkin_count == 1) {
            gate_opened = true; // 輪流指定制：靠 checkin_turn/designee，不用 checkin_pending
        }
    }
    if (boss && boss->full_checkin12 && cp % MAPLE_RAID_FULLCHECKIN_INTERVAL_SEC == 0) {
        room.fullcheckin_pending.clear();
        for (auto& m : room.members) room.fullcheckin_pending.push_back(m.uid);
        gate_opened = true;
    }
    if (boss && boss->guess_game && cp >= room.next_guess_secs && !room.members.empty()) {
        room.guess_active = true;
        room.guess_uid    = room.members[std::uniform_int_distribution<int>(0, (int)room.members.size() - 1)(rng)].uid;
        room.guess_secret = guess_gen_secret();
        room.guess_history.clear();
        room.guess_note.clear();
        gate_opened = true;
    }
    // 輪盤對決：真的開一場互動對決（玩家自己按開槍/過），暫停計時直到整場（含可能的重試）結束
    if (boss && boss->roulette_duel && cp % MAPLE_RAID_ROULETTE_INTERVAL_SEC == 0 && !room.members.empty()) {
        auto& p1m = room.members[std::uniform_int_distribution<int>(0, (int)room.members.size() - 1)(rng)];
        room.rd_first_uid = p1m.uid;
        maple_raid_rd_start_locked(room, p1m.uid, false);
        room.roulette_note.clear();
        gate_opened = true;
    }
    if (!gate_opened) room.resume_at = now; // 沒有要等簽到/猜數字/輪盤對決，直接繼續跑
}
static int64_t maple_raid_progress_secs_locked(MapleRaidRoom& room, time_t now) {
    if (room.resume_at <= 0) return room.accum_secs; // 暫停中
    int64_t live = room.accum_secs + (int64_t)(now - room.resume_at);
    const MapleRaidBossDef* boss = maple_find_raid_boss(room.boss_key);
    int64_t cp = maple_raid_next_checkpoint(room, boss);
    if (live >= cp) {
        maple_raid_reach_checkpoint_locked(room, boss, cp, now);
        // 處理完一個 checkpoint 後可能立刻又接著下一個（例如 resume_at 被設回 now，但下一個 checkpoint 剛好也到了）；
        // 用迴圈滾到真的需要暫停或追上現在時間為止，避免長時間沒人互動時漏掉中間的輪盤/到期事件。
        for (int guard = 0; guard < 1000 && room.resume_at > 0; guard++) {
            live = room.accum_secs + (int64_t)(now - room.resume_at);
            cp = maple_raid_next_checkpoint(room, boss);
            if (live < cp) break;
            maple_raid_reach_checkpoint_locked(room, boss, cp, now);
        }
        return room.accum_secs;
    }
    return live;
}
// 目前這一輪暫停，輪到哪一位隊員簽到（輪流指定，見 MapleRaidRoom::checkin_turn）；members 為空時回傳 0
static dpp::snowflake maple_raid_checkin_designee(const MapleRaidRoom& room) {
    if (room.members.empty()) return 0;
    return room.members[room.checkin_turn % room.members.size()].uid;
}
// 這一輪暫停是否等著某人簽到（12分鐘全員點名／5分鐘點名制看各自的 pending 名單；5分鐘輪流制看 designee）
static bool maple_raid_can_checkin(const MapleRaidRoom& room, const MapleRaidBossDef* boss, dpp::snowflake uid) {
    if (std::find(room.fullcheckin_pending.begin(), room.fullcheckin_pending.end(), uid) != room.fullcheckin_pending.end())
        return true;
    bool pool_mode = boss && (boss->checkin_count >= 2 || (boss->checkin_count == 1 && boss->checkin_random));
    if (pool_mode)
        return std::find(room.checkin_pending.begin(), room.checkin_pending.end(), uid) != room.checkin_pending.end();
    return !room.guess_active && maple_raid_checkin_designee(room) == uid;
}
// 幫 uid 簽到（跟按「簽到」按鈕一樣：5分鐘點名＋12分鐘全員點名一起簽掉，關卡都過了就恢復計時）。
// 呼叫前必須持有 data_mutex；回傳 true＝真的簽到了，false＝現在不能簽（沒暫停／不是隊員／還沒輪到）
static bool maple_raid_do_checkin_locked(MapleRaidRoom& room, dpp::snowflake uid, time_t now) {
    if (room.state != "fighting" || room.resume_at > 0 || !maple_raid_room_has_member(room, uid)) return false;
    const MapleRaidBossDef* boss = maple_find_raid_boss(room.boss_key);
    if (!maple_raid_can_checkin(room, boss, uid)) return false;
    bool pool_mode = boss && (boss->checkin_count >= 2 || (boss->checkin_count == 1 && boss->checkin_random));
    bool checkin_done = true; // 輪流制：這個人簽到了這關就過了
    if (pool_mode) {
        auto& pend = room.checkin_pending;
        pend.erase(std::remove(pend.begin(), pend.end(), uid), pend.end());
        checkin_done = pend.empty();
    } else if (boss && boss->checkin_count == 1) {
        room.checkin_turn = (room.checkin_turn + 1) % (int)room.members.size(); // 輪到下一位
    }
    auto& fpend = room.fullcheckin_pending;
    fpend.erase(std::remove(fpend.begin(), fpend.end(), uid), fpend.end());
    if (checkin_done && fpend.empty() && !room.guess_active && !room.rd_active) {
        room.resume_at = now;
        room.shield_buff_active = false; // 聖盾護鎧：真正簽到完成，收回跳過期間的+10%
    }
    return true;
}
// 被指定的人送出一次猜測（guess 必須已經通過 guess_valid）。呼叫前必須持有 data_mutex
enum MapleRaidGuessResult { MRG_IGNORED, MRG_WRONG, MRG_CORRECT, MRG_FAILED };
static MapleRaidGuessResult maple_raid_apply_guess_locked(MapleRaidRoom& room, dpp::snowflake uid,
                                                          const std::string& guess, time_t now) {
    if (room.state != "fighting" || !room.guess_active || room.guess_uid != uid) return MRG_IGNORED;
    std::string ab = guess_calc_ab(room.guess_secret, guess);
    room.guess_history.push_back({guess, ab});
    int tries = (int)room.guess_history.size();
    std::string who = "<@" + std::to_string((uint64_t)uid) + ">";
    if (ab == "4A0B") {
        room.dmg_mult_x10 = maple_raid_guess_mult_x10(tries);
        // 復甦之光（主教四轉）：整場突襲第一次猜數字，猜中時傷害倍率再 ×2
        bool revive_now = !room.revive_used && maple_raid_team_has_revive_locked(room);
        if (revive_now) room.dmg_mult_x10 *= 2;
        room.revive_used = true; // 只算第一次猜數字
        room.guess_active = false;
        room.next_guess_secs = room.accum_secs + MAPLE_RAID_GUESS_INTERVAL_SEC;
        room.guess_note = "🎯 " + who + " 第 " + std::to_string(tries) + " 次猜中（答案 `" + room.guess_secret
                        + "`）！接下來 " + std::to_string(MAPLE_RAID_GUESS_INTERVAL_SEC / 60) + " 分鐘傷害 "
                        + maple_raid_mult_text(room.dmg_mult_x10)
                        + (revive_now ? "（✨ 復甦之光：第一次猜數字額外 ×2）" : "");
        if (room.checkin_pending.empty() && room.fullcheckin_pending.empty() && !room.rd_active) room.resume_at = now;
        return MRG_CORRECT;
    }
    if (tries >= MAPLE_RAID_GUESS_MAX_TRIES) { room.revive_used = true; return MRG_FAILED; }
    return MRG_WRONG;
}

// 目前已經打掉多少血量；呼叫前必須持有 data_mutex
static int64_t maple_raid_damage_dealt_locked(MapleRaidRoom& room, time_t now) {
    int64_t secs = maple_raid_progress_secs_locked(room, now);
    double live = 0.0;
    if (room.resume_at > 0) {
        live = (secs - room.accum_secs) * maple_raid_dmg_per_sec_locked(room);
    }
    return (int64_t)llround(room.accum_dmg + live);
}

// ─── 突襲首領：房間狀態存檔（全服共用，跟野外首領一樣不能塞進每人物件迴圈裡）──────
static const std::string MAPLE_RAID_ROOMS_FILE = "maple_raid_rooms.json";
static void save_maple_raid_rooms() {
    nlohmann::json j = nlohmann::json::array();
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [id, r] : maple_raid_rooms) {
            nlohmann::json members = nlohmann::json::array();
            for (auto& m : r.members)
                members.push_back({{"uid", (uint64_t)m.uid}, {"display_name", m.display_name}, {"claim", m.claim}});
            j.push_back({
                {"id", r.id}, {"boss_key", r.boss_key}, {"leader_uid", (uint64_t)r.leader_uid},
                {"channel_id", (uint64_t)r.channel_id}, {"members", members}, {"state", r.state},
                {"team_dps_x100", r.team_dps_x100}, {"accum_secs", r.accum_secs},
                {"resume_at", (int64_t)r.resume_at}, {"checkin_turn", r.checkin_turn},
                {"created_at", (int64_t)r.created_at},
                {"accum_dmg", r.accum_dmg}, {"dmg_mult_x10", r.dmg_mult_x10},
                {"checkin_pending", [&]{ nlohmann::json a = nlohmann::json::array();
                                         for (auto p : r.checkin_pending) a.push_back((uint64_t)p); return a; }()},
                {"next_guess_secs", r.next_guess_secs}, {"guess_active", r.guess_active},
                {"guess_uid", (uint64_t)r.guess_uid}, {"guess_secret", r.guess_secret},
                {"guess_history", [&]{ nlohmann::json a = nlohmann::json::array();
                                       for (auto& [g, res] : r.guess_history) a.push_back({g, res}); return a; }()},
                {"guess_note", r.guess_note},
                {"fullcheckin_pending", [&]{ nlohmann::json a = nlohmann::json::array();
                                             for (auto p : r.fullcheckin_pending) a.push_back((uint64_t)p); return a; }()},
                {"dmg_mult_until_secs", r.dmg_mult_until_secs},
                {"dmg_disabled_until_secs", r.dmg_disabled_until_secs},
                {"dmg_disabled_uids", [&]{ nlohmann::json a = nlohmann::json::array();
                                          for (auto p : r.dmg_disabled_uids) a.push_back((uint64_t)p); return a; }()},
                {"roulette_note", r.roulette_note},
                {"rd_active", r.rd_active}, {"rd_uid", (uint64_t)r.rd_uid},
                {"rd_first_uid", (uint64_t)r.rd_first_uid}, {"rd_is_retry", r.rd_is_retry},
                {"rd_bullet_chamber", r.rd_bullet_chamber}, {"rd_current_chamber", r.rd_current_chamber},
                {"rd_chamber5_shooter", (uint64_t)r.rd_chamber5_shooter}, {"rd_chamber5_by_computer", r.rd_chamber5_by_computer},
                {"rd_player_turn", r.rd_player_turn}, {"rd_shots_this_turn", r.rd_shots_this_turn},
                {"rd_log", r.rd_log},
                {"rd_call_uid", (uint64_t)r.rd_call_uid}, {"dmg_winner_uid", (uint64_t)r.dmg_winner_uid},
                {"rd_cheat_used", r.rd_cheat_used}, {"revive_used", r.revive_used},
                {"has_companion", r.has_companion},
                {"trio_mode", r.trio_mode},
                {"shield_skips_used", r.shield_skips_used}, {"shield_buff_active", r.shield_buff_active},
            });
        }
    }
    std::lock_guard<std::mutex> io_lk(io_mutex);
    atomic_write(MAPLE_RAID_ROOMS_FILE, j.dump(2));
}
static void load_maple_raid_rooms() {
    std::ifstream f(MAPLE_RAID_ROOMS_FILE);
    if (!f.is_open()) return;
    try {
        nlohmann::json j; f >> j;
        std::lock_guard<std::mutex> lk(data_mutex);
        uint64_t max_seq = 0;
        for (auto& v : j) {
            MapleRaidRoom r;
            r.id            = v.value("id", std::string());
            r.boss_key      = v.value("boss_key", std::string());
            r.leader_uid    = dpp::snowflake(v.value("leader_uid", (uint64_t)0));
            r.channel_id    = dpp::snowflake(v.value("channel_id", (uint64_t)0));
            r.state         = v.value("state", std::string("waiting"));
            r.team_dps_x100 = v.value("team_dps_x100", (int64_t)0);
            r.accum_secs    = v.value("accum_secs", (int64_t)0);
            r.resume_at     = (time_t)v.value("resume_at", (int64_t)0);
            r.checkin_turn  = v.value("checkin_turn", 0);
            r.created_at    = (time_t)v.value("created_at", (int64_t)0);
            // 舊存檔沒有 accum_dmg：當時傷害固定是 秒數×DPS
            r.accum_dmg     = v.contains("accum_dmg") ? v.value("accum_dmg", 0.0) : r.accum_secs * (r.team_dps_x100 / 100.0);
            r.dmg_mult_x10  = v.value("dmg_mult_x10", 10);
            if (v.contains("checkin_pending") && v["checkin_pending"].is_array())
                for (auto& p : v["checkin_pending"]) r.checkin_pending.push_back(dpp::snowflake(p.get<uint64_t>()));
            r.next_guess_secs = v.value("next_guess_secs", (int64_t)0);
            r.guess_active  = v.value("guess_active", false);
            r.guess_uid     = dpp::snowflake(v.value("guess_uid", (uint64_t)0));
            r.guess_secret  = v.value("guess_secret", std::string());
            if (v.contains("guess_history") && v["guess_history"].is_array())
                for (auto& h : v["guess_history"])
                    if (h.is_array() && h.size() == 2) r.guess_history.push_back({h[0].get<std::string>(), h[1].get<std::string>()});
            if (r.guess_active && !guess_valid(r.guess_secret)) r.guess_secret = guess_gen_secret();
            r.guess_note    = v.value("guess_note", std::string());
            if (v.contains("fullcheckin_pending") && v["fullcheckin_pending"].is_array())
                for (auto& p : v["fullcheckin_pending"]) r.fullcheckin_pending.push_back(dpp::snowflake(p.get<uint64_t>()));
            r.dmg_mult_until_secs     = v.value("dmg_mult_until_secs", (int64_t)-1);
            r.dmg_disabled_until_secs = v.value("dmg_disabled_until_secs", (int64_t)-1);
            if (v.contains("dmg_disabled_uids") && v["dmg_disabled_uids"].is_array())
                for (auto& p : v["dmg_disabled_uids"]) r.dmg_disabled_uids.push_back(dpp::snowflake(p.get<uint64_t>()));
            r.roulette_note = v.value("roulette_note", std::string());
            r.rd_active            = v.value("rd_active", false);
            r.rd_uid               = dpp::snowflake(v.value("rd_uid", (uint64_t)0));
            r.rd_first_uid         = dpp::snowflake(v.value("rd_first_uid", (uint64_t)0));
            r.rd_is_retry          = v.value("rd_is_retry", false);
            r.rd_bullet_chamber    = v.value("rd_bullet_chamber", 0);
            r.rd_current_chamber   = v.value("rd_current_chamber", 1);
            r.rd_chamber5_shooter  = dpp::snowflake(v.value("rd_chamber5_shooter", (uint64_t)0));
            r.rd_chamber5_by_computer = v.value("rd_chamber5_by_computer", false);
            r.rd_player_turn       = v.value("rd_player_turn", true);
            r.rd_shots_this_turn   = v.value("rd_shots_this_turn", 0);
            if (v.contains("rd_log") && v["rd_log"].is_array())
                for (auto& s : v["rd_log"]) r.rd_log.push_back(s.get<std::string>());
            r.rd_call_uid    = dpp::snowflake(v.value("rd_call_uid", (uint64_t)0));
            r.rd_cheat_used  = v.value("rd_cheat_used", false);
            r.revive_used    = v.value("revive_used", false);
            r.dmg_winner_uid = dpp::snowflake(v.value("dmg_winner_uid", (uint64_t)0));
            r.has_companion = v.value("has_companion", false);
            r.trio_mode     = v.value("trio_mode", false);
            r.shield_skips_used  = v.value("shield_skips_used", 0);
            r.shield_buff_active = v.value("shield_buff_active", false);
            if (v.contains("members") && v["members"].is_array()) {
                for (auto& mv : v["members"]) {
                    MapleRaidMember m;
                    m.uid          = dpp::snowflake(mv.value("uid", (uint64_t)0));
                    m.display_name = mv.value("display_name", std::string());
                    m.claim        = mv.value("claim", true);
                    r.members.push_back(m);
                }
            }
            if (r.id.empty()) continue;
            maple_raid_rooms[r.id] = r;
            try { uint64_t n = std::stoull(r.id.substr(r.id.rfind('_') + 1)); if (n >= max_seq) max_seq = n + 1; } catch (...) {}
        }
        if (max_seq > 0) maple_raid_room_seq = max_seq;
    } catch (...) {}
}

// ─── Persistence ─────────────────────────────────────────────────────────────

static const std::string MAPLE_DATA_FILE = "maple_data.json";

static void save_maple_data() {
    nlohmann::json j;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [uid, c] : maple_data) {
            j[std::to_string((uint64_t)uid)] = {
                {"level",             c.level},
                {"exp",               c.exp},
                {"coins",             c.coins},
                {"def",               c.def},
                {"max_hp",            c.max_hp},
                {"str_stat",          c.str_stat},
                {"dex_stat",          c.dex_stat},
                {"int_stat",          c.int_stat},
                {"luk_stat",          c.luk_stat},
                {"ap_reset_used",     c.ap_reset_used},
                {"job",               c.job},
                {"eq_weapon",         c.eq_weapon},
                {"eq_offhand",        c.eq_offhand},
                {"eq_earring",        c.eq_earring},
                {"eq_ring",           c.eq_ring},
                {"eq_ring2",          c.eq_ring2},
                {"eq_necklace",       c.eq_necklace},
                {"eq_helmet",         c.eq_helmet},
                {"eq_glove",          c.eq_glove},
                {"eq_clothes",        c.eq_clothes},
                {"eq_shoes",          c.eq_shoes},
                {"weapon_mastery",    c.weapon_mastery},
                {"skill_levels",      c.skill_levels},
                {"skill_reset_used",  c.skill_reset_used},
                {"scrolls",           c.scrolls},
                {"boxes",             c.boxes},
                {"equipment",         c.equipment},
                {"enh_next_id",       c.enh_next_id},
                {"enh_items",         [&]{
                    nlohmann::json arr = nlohmann::json::array();
                    for (auto& e : c.enh_items) arr.push_back(mv_enh_to_json(e));
                    return arr;
                }()},
                {"adv_atk_skill",     c.adv_atk_skill},
                {"adv_region",        c.adv_region},
                {"adv_started_at",    (int64_t)c.adv_started_at},
                {"adv_last_bracket",  c.adv_last_bracket},
                {"wb_region",         c.wb_region},
                {"wb_started_at",     (int64_t)c.wb_started_at},
                {"wb_required_secs",  c.wb_required_secs},
                {"wb_epoch",          c.wb_epoch},
                {"nm_explore_until",  (int64_t)c.nm_explore_until},
                {"nm_explore_region", c.nm_explore_region},
                {"monsters_defeated", c.monsters_defeated},
                {"token_week_id",     c.token_week_id},
                {"token_week_spent",  c.token_week_spent},
                {"raid_room_id",      c.raid_room_id},
                {"raid_week_id",      c.raid_week_id},
                {"raid_week_used",    c.raid_week_used},
                {"raid_week_extra",   c.raid_week_extra},
                {"raid_clears",       c.raid_clears},
                {"faction_key",       c.faction_key},
                {"faction_donate_week_id",   c.faction_donate_week_id},
                {"faction_donate_week_used", c.faction_donate_week_used},
                {"faction_vote_for",  (uint64_t)c.faction_vote_for},
                {"created_at",        (int64_t)c.created_at},
                {"companion_buff",    c.companion_buff},
                {"companion_owned",   c.companion_owned},
                {"job4_stage",        c.job4_stage},
                {"job4_medium",       c.job4_medium},
                {"bonus_sp",          c.bonus_sp},
                {"bonus_ap",          c.bonus_ap},
                {"knight4_enchant_choice", c.knight4_enchant_choice},
                {"skill_book_cap",    c.skill_book_cap},
            };
        }
    }
    std::lock_guard<std::mutex> io_lk(io_mutex);
    atomic_write(MAPLE_DATA_FILE, j.dump(2));
}

static void load_maple_data() {
    std::ifstream f(MAPLE_DATA_FILE);
    if (!f.is_open()) return;
    try {
        nlohmann::json j; f >> j;
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [k, v] : j.items()) {
            dpp::snowflake uid(std::stoull(k));
            MapleCharacter c;
            c.uid               = uid;
            c.level             = v.value("level",             1);
            c.exp               = v.value("exp",               (int64_t)0);
            c.coins             = v.value("coins",              (int64_t)0);
            c.def               = v.value("def",               5);
            c.max_hp            = v.value("max_hp",            50);
            c.str_stat          = v.value("str_stat",          4);
            c.dex_stat          = v.value("dex_stat",          4);
            c.int_stat          = v.value("int_stat",          4);
            c.luk_stat          = v.value("luk_stat",          4);
            c.ap_reset_used     = v.value("ap_reset_used",     false);
            c.job               = v.value("job",               std::string("beginner"));
            c.eq_weapon         = v.value("eq_weapon",         std::string("wooden_sword"));
            c.eq_offhand        = v.value("eq_offhand",        std::string());
            c.eq_earring        = v.value("eq_earring",        std::string());
            c.eq_ring           = v.value("eq_ring",           std::string());
            c.eq_ring2          = v.value("eq_ring2",          std::string());
            c.eq_necklace       = v.value("eq_necklace",       std::string());
            c.eq_helmet         = v.value("eq_helmet",         std::string());
            c.eq_glove          = v.value("eq_glove",          std::string());
            c.eq_clothes        = v.value("eq_clothes",        std::string());
            c.eq_shoes          = v.value("eq_shoes",          std::string());
            c.weapon_mastery    = v.value("weapon_mastery",    0.10);
            if (v.contains("skill_levels") && v["skill_levels"].is_object())
                c.skill_levels  = v["skill_levels"].get<std::map<std::string,int>>();
            c.skill_reset_used  = v.value("skill_reset_used",  false);
            if (v.contains("scrolls") && v["scrolls"].is_object())
                c.scrolls       = v["scrolls"].get<std::map<std::string,int>>();
            if (v.contains("boxes") && v["boxes"].is_object())
                c.boxes         = v["boxes"].get<std::map<std::string,int>>();
            if (v.contains("equipment") && v["equipment"].is_object())
                c.equipment     = v["equipment"].get<std::map<std::string,int>>();
            c.enh_next_id       = v.value("enh_next_id", 1);
            if (v.contains("enh_items") && v["enh_items"].is_array()) {
                for (auto& ej : v["enh_items"]) {
                    MapleEnhItem e = mv_enh_from_json(ej);
                    if (e.id > 0 && !e.base_key.empty()) c.enh_items.push_back(e);
                }
            }
            c.adv_atk_skill     = v.value("adv_atk_skill",     std::string());
            c.adv_region        = v.value("adv_region",        std::string());
            c.adv_started_at    = (time_t)v.value("adv_started_at", (int64_t)0);
            c.adv_last_bracket  = v.value("adv_last_bracket",  -1);
            c.wb_region         = v.value("wb_region",         std::string());
            c.wb_started_at     = (time_t)v.value("wb_started_at", (int64_t)0);
            c.wb_required_secs  = v.value("wb_required_secs",  (int64_t)0);
            c.wb_epoch          = v.value("wb_epoch",          (int64_t)0);
            c.nm_explore_until  = (time_t)v.value("nm_explore_until", (int64_t)0);
            c.nm_explore_region = v.value("nm_explore_region", std::string());
            c.monsters_defeated = v.value("monsters_defeated", (int64_t)0);
            c.token_week_id     = v.value("token_week_id",    (int64_t)0);
            c.token_week_spent  = v.value("token_week_spent", (int64_t)0);
            c.raid_room_id      = v.value("raid_room_id",     std::string());
            c.raid_week_id      = v.value("raid_week_id",     (int64_t)0);
            c.raid_week_used    = v.value("raid_week_used",   0);
            c.raid_week_extra   = v.value("raid_week_extra",  0);
            if (v.contains("raid_clears") && v["raid_clears"].is_object())
                c.raid_clears   = v["raid_clears"].get<std::map<std::string,int>>();
            c.faction_key       = v.value("faction_key",      std::string());
            c.faction_donate_week_id   = v.value("faction_donate_week_id",   (int64_t)0);
            c.faction_donate_week_used = v.value("faction_donate_week_used", 0);
            c.faction_vote_for  = (dpp::snowflake)v.value("faction_vote_for", (uint64_t)0);
            c.created_at        = (time_t)v.value("created_at", (int64_t)0);
            c.companion_buff    = v.value("companion_buff",    std::string());
            c.job4_stage        = v.value("job4_stage",        0);
            c.job4_medium       = v.value("job4_medium",       std::string());
            c.bonus_sp          = v.value("bonus_sp",           0);
            c.bonus_ap          = v.value("bonus_ap",           0);
            c.knight4_enchant_choice = v.value("knight4_enchant_choice", std::string());
            if (v.contains("skill_book_cap") && v["skill_book_cap"].is_object())
                for (auto& [k, cap] : v["skill_book_cap"].items()) c.skill_book_cap[k] = cap.get<int>();
            if (v.contains("companion_owned") && v["companion_owned"].is_object()) {
                for (auto& [k, t] : v["companion_owned"].items())
                    if (t.is_number()) c.companion_owned[k] = (time_t)t.get<int64_t>();
            } else {
                // 舊存檔：只有一個 companion_buff + companion_until，轉成「已購買這一個buff」
                int64_t until = v.value("companion_until", (int64_t)0);
                if (!c.companion_buff.empty() && until > 0) c.companion_owned[c.companion_buff] = (time_t)until;
            }
            maple_data[uid] = c;
        }
    } catch (...) {}
}

// 取得（必要時建立）玩家的楓之谷角色
static MapleCharacter maple_get_or_create(dpp::snowflake uid) {
    std::lock_guard<std::mutex> lk(data_mutex);
    auto it = maple_data.find(uid);
    if (it != maple_data.end()) return it->second;
    MapleCharacter c;
    c.uid = uid;
    c.created_at = time(nullptr);
    maple_data[uid] = c;
    return c;
}

// ─── 訊息畫面 ───────────────────────────────────────────────────────────────

static dpp::message make_maple_home_msg(dpp::snowflake uid, const std::string& display_name,
                                        const std::string& avatar_url) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    const MapleJobDef& job = maple_job_of(c);

    std::string content = "## 🍁 瘋子谷世界\n";
    content += "職業：**" + maple_job_display_name(c) + "**\n";
    if (c.level >= MAPLE_LEVEL_CAP) {
        content += "**Lv. " + std::to_string(c.level) + "**　（已達等級上限）\n";
    } else {
        int64_t need = maple_exp_to_next(c.level);
        content += "**Lv. " + std::to_string(c.level) + "**　" + hp_bar((int)c.exp, (int)need, 10)
                 + "　" + std::to_string(c.exp) + "/" + std::to_string(need) + " EXP\n";
    }
    if (maple_exp_mult(c) > 1.0)
        content += "🔰 新手加成：**未滿 " + std::to_string(MAPLE_ROOKIE_EXP_LEVEL)
                 + " 級升級所需經驗只要 1/" + std::to_string((int)MAPLE_ROOKIE_EXP_MULT) + "**\n";
    if (maple_exp_event_mult() > 1.0)
        content += "🔥 經驗活動進行中：冒險經驗值 **" + (maple_exp_event.tiers.empty() ? "×" + maple_fmt_num(maple_exp_event_mult())
                                                    : exp_tiers_desc(maple_exp_event.tiers, maple_exp_event.mult)
                                                      + "（你的等級 ×" + maple_fmt_num(maple_exp_event_mult_for(c)) + "）")
                 + "**，到 <t:" + std::to_string((int64_t)maple_exp_event.until) + ":R>\n";
    if (maple_drop_event_boxes() > 0)
        content += "🎁 掉落活動進行中：野外首領每次擊殺掉 **" + std::to_string(maple_drop_event_boxes())
                 + "** 個該首領寶箱，到 <t:" + std::to_string((int64_t)maple_drop_event.until) + ":R>\n";
    content += "🪙 瘋幣：**" + std::to_string(c.coins) + "**\n\n";
    content += "**⚔️ 屬性**\n";
    content += "主屬性：" + maple_stat_name(job.primary_stat) + " **" + maple_stat_breakdown(c, job.primary_stat) + "**　"
             + "副屬性：" + maple_stat_name(job.secondary_stat) + " **" + maple_stat_breakdown(c, job.secondary_stat) + "**\n";
    content += "攻擊力 **" + std::to_string(maple_atk_power_base_min(c)) + " ~ " + std::to_string(maple_atk_power_base_max(c)) + "**\n";
    {
        int spd = maple_atk_speed_sec(c);
        int eff = maple_eff_atk_interval(c);
        content += "⚡ 攻速：**" + maple_atk_speed_name(spd) + "**（" + std::to_string(spd) + " 秒／下";
        if (eff != spd) content += " → 技能後 " + std::to_string(eff) + " 秒";
        content += "）\n";
    }
    // 防禦力／生命值暫時不顯示（欄位保留，之後可能用到）
    {
        const MapleSkillDef* atk_sd = maple_current_atk_skill(c);
        content += "⚔️ 目前攻擊方式：**" + (atk_sd ? atk_sd->name : std::string("普通攻擊")) + "**\n";
        double crit = maple_buff_value(c, "eagle_eye") + maple_buff_value(c, "power_throw")
                    + maple_skill_level(c, "angel_blessing") * 5.0 + maple_buff_value(c, "xbow_ranger_scope");
        if (crit > 0)
            content += "🎯 爆擊率：**" + std::to_string((int)crit) + "%**（爆擊 2 倍傷害）\n";
        int rest = maple_eff_rest_sec(c);
        if (rest != (int)MAPLE_ADV_REST_SEC)
            content += "😮‍💨 冒險擊殺後休息：**" + std::to_string(rest) + " 秒**\n";
    }
    content += "👑 累計擊敗首領：**" + std::to_string(c.monsters_defeated) + "**\n";
    content += "🌟 剩餘技能點：**" + std::to_string(maple_sp_unspent(c)) + "**\n";
    if (!maple_equip_unlocked(c)) content += "🔒 「換裝自由」點滿後開放裝備系統\n";
    if (!maple_ap_unlocked(c))    content += "🔒 「能力值自由」點滿後開放能力值系統\n";
    if (maple_is_adventuring(c))  content += "🗺️ 冒險中，無法調整裝備、能力值與攻擊方式\n";

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE8, 0x7A, 0x41));
    container.add_component_v2(v2_section(content, avatar_url));

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🔢 能力值").set_id("maple_ap_" + uid_s).set_style(dpp::cos_primary)
        .set_disabled(!maple_ap_unlocked(c) || maple_is_adventuring(c)));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🎽 裝備").set_id("maple_eq_" + uid_s).set_style(dpp::cos_primary)
        .set_disabled(!maple_equip_unlocked(c) || maple_is_adventuring(c)));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🔮 潛能").set_id("maple_potential_" + uid_s).set_style(dpp::cos_primary)
        .set_disabled(!maple_equip_unlocked(c) || maple_is_adventuring(c)));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🌟 技能").set_id("maple_skill_" + uid_s).set_style(dpp::cos_success));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🗺️ 冒險").set_id("maple_adv_" + uid_s).set_style(dpp::cos_success));
    msg.add_component_v2(row);

    dpp::component row2; row2.set_type(dpp::cot_action_row);
    row2.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("⚔️ 攻擊方式").set_id("maple_atktype_" + uid_s).set_style(dpp::cos_secondary)
        .set_disabled(maple_is_adventuring(c)));
    row2.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🎒 背包").set_id("maple_bag_" + uid_s + "_scroll").set_style(dpp::cos_secondary));
    row2.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🏪 商店").set_id("maple_shop_" + uid_s).set_style(dpp::cos_secondary));
    row2.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("👻 假人夥伴").set_id("maple_companion_" + uid_s).set_style(dpp::cos_secondary));
    // 轉職按鈕移到這排（原本那排放不下「潛能」，5顆上限）
    if (maple_can_first_job(c)) {
        row2.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("⚡ 轉職").set_id("maple_j1open_" + uid_s).set_style(dpp::cos_success));
    } else if (maple_can_second_job(c)) {
        row2.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("⚡ 二轉").set_id("maple_j2open_" + uid_s).set_style(dpp::cos_success));
    } else if (maple_can_third_job(c)) {
        row2.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("⚡ 三轉").set_id("maple_j3open_" + uid_s).set_style(dpp::cos_success));
    } else if (maple_can_fourth_job(c)) {
        row2.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("⚡ 四轉").set_id("maple_j4open_" + uid_s).set_style(dpp::cos_success));
    }
    msg.add_component_v2(row2);

    dpp::component row3; row3.set_type(dpp::cot_action_row);
    row3.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🏆 排行榜").set_id("maple_rank_" + uid_s + "_all_all_0").set_style(dpp::cos_secondary));
    row3.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🐉 野外首領").set_id("maple_wb_" + uid_s).set_style(dpp::cos_danger));
    row3.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("💥 突襲首領").set_id("maple_ambush_" + uid_s).set_style(dpp::cos_secondary));
    row3.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🏳️ 陣營").set_id("maple_faction_" + uid_s).set_style(dpp::cos_secondary));
    row3.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🏠 大廳").set_id("lobby_main_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row3);

    dpp::component row4; row4.set_type(dpp::cot_action_row);
    row4.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("📐 試算").set_id("maple_calc_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row4);

    return msg;
}

// 「試算」：把冒險傷害實際套用的那條公式（跟 maple_adv_hits_to_kill 同一套，排除地圖/首領才有的那些倍率）
// 一步一步攤開給玩家看，所有數字都是直接呼叫真正在算傷害的那些函式，不是另外重算一份。
static dpp::message make_maple_calc_msg(dpp::snowflake uid) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    const MapleJobDef& job = maple_job_of(c);

    double angel_override = maple_companion_angel_override(c);
    double encourage_override = maple_companion_encourage_override(c);
    double crit_eye_override = maple_companion_crit_eye_override(c);
    int extra_wpn_atk = maple_faction_atk_bonus(c) + maple_companion_snowcrystal_bonus(c);

    std::string content = "## 📐 冒險傷害試算\n"
        "-# 以下都是直接套用目前角色實際在用的公式，只是把中間步驟列出來；不含地圖加成／等差懲罰／首領屬性克制，"
        "這些要看場合才會套用，各地圖/首領畫面的「預估收益」已經把它們算進去了。\n"
        "-# 😮‍💨 自身強化／衝鋒／無形弓／無形弩／藥劑精通／戰場脫離（＋）：這些不影響「每一下的傷害」，是縮短冒險擊殺後的休息時間，"
        "所以不會出現在下面的公式裡；目前休息秒數顯示在養成主畫面，換算成「每小時收益」已經算進每個地圖畫面的預估值。\n\n";

    const MapleSkillDef* atk_sd = maple_current_atk_skill(c);

    if (atk_sd && atk_sd->key == "bishop4_wrath") {
        int lvl = maple_skill_level(c, atk_sd->key);
        double pct = maple_buff_value(c, "bishop4_wrath");
        content += "目前攻擊方式：**" + atk_sd->name + "**（機制型固定傷害）\n\n"
                 + "這個技能不吃攻擊力／爆擊／防禦力，每一下直接扣怪物最大HP的固定百分比：\n"
                 + "**每下固定扣血 " + std::to_string((int)pct) + "%**　（Lv." + std::to_string(lvl) + "）\n\n"
                 + "-# 等級落差過大時這個固定百分比本身也會打折（跟其他攻擊方式一樣受等差懲罰），但不受裝備攻擊力／爆擊影響。";
    } else {
        double primary   = maple_stat_value(c, job.primary_stat);
        double secondary = maple_stat_value(c, job.secondary_stat);
        double pcoef = maple_primary_coef(c);
        double mastery = maple_eff_weapon_mastery(c);
        int64_t wpn_atk = maple_combat_wpn_atk(c, angel_override, encourage_override, extra_wpn_atk);

        content += "目前攻擊方式：**" + (atk_sd ? atk_sd->name : std::string("普通攻擊")) + "**\n\n";

        content += std::string("**① 屬性 × 係數**\n")
                 + "主屬性 " + maple_stat_name(job.primary_stat) + " " + maple_stat_breakdown(c, job.primary_stat)
                 + "　×　職業係數 " + maple_fmt_num(pcoef) + "\n"
                 + "副屬性 " + maple_stat_name(job.secondary_stat) + " " + maple_stat_breakdown(c, job.secondary_stat)
                 + "　×　副屬性係數 " + maple_fmt_num(job.secondary_coef) + "\n\n";

        content += "**② 武器攻擊力**：**" + std::to_string(wpn_atk) + "**　-# 裝備攻擊力（含卷軸／潛能／攻擊力%）＋陣營／飄雪結晶等額外攻擊力\n\n";

        content += std::string("**③ 基礎攻擊力**（技能係數套用前，＝①×②/100）\n")
                 + "最小：**" + std::to_string(maple_combat_base_atk_min(c, angel_override, extra_wpn_atk, encourage_override))
                 + "**　-# 主屬性只算 90% × 武器熟練度 " + std::to_string((int)llround(mastery * 100)) + "%\n"
                 + "最大：**" + std::to_string(maple_combat_base_atk_max(c, angel_override, extra_wpn_atk, encourage_override))
                 + "**　-# 主屬性係數全開\n\n";

        content += "**④ 技能係數**\n";
        if (atk_sd) {
            int lvl = maple_skill_level(c, atk_sd->key);
            double base_coef = atk_sd->values[lvl - 1];
            double bonus_pct = maple_skill_coef_bonus_pct(c, atk_sd->key, crit_eye_override);
            int hits = maple_effective_hits(c, *atk_sd);
            content += atk_sd->name + "：基礎 " + maple_fmt_num(base_coef) + "%"
                     + (bonus_pct > 0 ? " + 技能加成 " + maple_fmt_num(bonus_pct) + "%" : "")
                     + " = **" + maple_fmt_num(base_coef + bonus_pct) + "%**"
                     + (hits > 1 ? "　（×" + std::to_string(hits) + " 下）" : "") + "\n\n";
        } else {
            content += "普通攻擊，沒有技能係數（視為基礎攻擊力 100%）\n\n";
        }

        double pct_bonus = maple_job_dmg_pct_bonus(c);
        content += "**⑤ 總傷害加成**：" + (pct_bonus > 0 ? "**+" + maple_fmt_num(pct_bonus * 100) + "%**（來自狂躁／屬性賦予／騎士附魔等技能）" : "無") + "\n\n";

        int64_t main_min = maple_atk_power_min(c, angel_override, extra_wpn_atk, encourage_override, crit_eye_override);
        int64_t main_max = maple_atk_power_max(c, angel_override, extra_wpn_atk, encourage_override, crit_eye_override);
        content += "**⑥ 單次攻擊傷害**：**" + std::to_string(main_min) + " ~ " + std::to_string(main_max) + "**\n";

        double crit_p = maple_crit_avg_mult(c, angel_override, crit_eye_override) - 1.0;
        bool adv_rain_weak = maple_skill_level(c, "dagger_kid4_rain") > 0;
        double p_min = 0, p_max = 0, fu_min = 0, fu_max = 0, dm_min = 0, dm_max = 0;
        maple_poison_extra_dmg(c, angel_override, extra_wpn_atk, encourage_override, adv_rain_weak, p_min, p_max);
        maple_followup_extra_dmg(c, angel_override, extra_wpn_atk, encourage_override, crit_p, fu_min, fu_max);
        maple_deathmark_extra_dmg(c, angel_override, extra_wpn_atk, encourage_override, dm_min, dm_max);
        double extra_min = p_min + fu_min + dm_min, extra_max = p_max + fu_max + dm_max;
        if (extra_max > 0)
            content += "➕ 額外追加一下（飛毒殺／補刀／索命等被動技能）：**" + std::to_string((int64_t)llround(extra_min))
                     + " ~ " + std::to_string((int64_t)llround(extra_max)) + "**\n";
        content += "\n";

        double crit_mult = maple_crit_avg_mult(c, angel_override, crit_eye_override);
        content += "**⑦ 爆擊期望倍率**：**×" + maple_fmt_num(crit_mult) + "**　-# 已經把爆擊率與爆擊傷害一起算成平均倍率\n\n";

        double final_avg = ((main_min + main_max) / 2.0 + (extra_min + extra_max) / 2.0) * crit_mult;
        content += "**結論：平均每次攻擊約造成 " + std::to_string((int64_t)llround(final_avg)) + " 點傷害**\n"
                 + "-# 不含怪物防禦力；實際冒險時還要再扣掉目標的防禦力才是真正扣的血量";
    }

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x9B, 0x59, 0xB6));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(content));
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

// ─── 排行榜：依 等級 → 經驗值 排序 ──────────────────────────────────────────
static const int MAPLE_RANK_PAGE_SIZE = 10;

// 排行榜職業篩選分類：key -> 顯示名稱（含它的一二轉，用 maple_base_job 判斷屬於哪個一轉底）
static const std::vector<std::pair<std::string,std::string>> MAPLE_RANK_FILTERS = {
    {"all",    "全部職業"},
    {"warrior","劍士（含轉職）"},
    {"mage",   "法師（含轉職）"},
    {"thief",  "盜賊（含轉職）"},
    {"archer", "弓箭手（含轉職）"},
};
static std::string maple_rank_filter_label(const std::string& key) {
    for (auto& f : MAPLE_RANK_FILTERS) if (f.first == key) return f.second;
    return "全部職業";
}
// 某一轉職業底下的二轉分支（例如弓箭手 → 獵人／弩弓手），排行榜二層篩選用
static std::vector<const MapleJobDef*> maple_rank_tier2_branches(const std::string& tier1) {
    std::vector<const MapleJobDef*> out;
    for (auto& j : MAPLE_JOBS) if (j.tier == 2 && j.parent == tier1) out.push_back(&j);
    return out;
}

static dpp::message make_maple_rank_msg(dpp::snowflake uid, int page, const std::string& filter = "all", const std::string& subfilter = "all") {
    std::string uid_s = std::to_string((uint64_t)uid);
    std::vector<const MapleJobDef*> branches = filter == "all" ? std::vector<const MapleJobDef*>{} : maple_rank_tier2_branches(filter);
    std::string sub = subfilter;
    if (!branches.empty()) {
        bool valid = sub == "all";
        for (auto* b : branches) if (b->key == sub) valid = true;
        if (!valid) sub = "all";
    } else sub = "all";

    std::vector<std::tuple<int, int64_t, dpp::snowflake>> board; // (level, exp, uid)
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [u, ch] : maple_data) {
            if (filter != "all" && maple_base_job(ch) != filter) continue;
            if (sub != "all" && maple_tier2_base_job(ch) != sub) continue;
            board.push_back({ch.level, ch.exp, u});
        }
    }
    std::sort(board.begin(), board.end(), [](auto& a, auto& b) {
        if (std::get<0>(a) != std::get<0>(b)) return std::get<0>(a) > std::get<0>(b);
        return std::get<1>(a) > std::get<1>(b);
    });

    int total = (int)board.size();
    int pages = std::max(1, (total + MAPLE_RANK_PAGE_SIZE - 1) / MAPLE_RANK_PAGE_SIZE);
    if (page < 0) page = 0;
    if (page >= pages) page = pages - 1;

    int my_rank = -1;
    for (int i = 0; i < total; i++)
        if (std::get<2>(board[i]) == uid) { my_rank = i + 1; break; }

    static const char* MEDALS[] = {"🥇", "🥈", "🥉"};
    std::string sub_label;
    if (sub != "all") for (auto* b : branches) if (b->key == sub) sub_label = " → " + b->name + "系";
    std::string content = "## 🏆 養成排行榜\n依 **等級 → 經驗值** 排序，分類：**" + maple_rank_filter_label(filter) + sub_label
                         + "**（共 " + std::to_string(total) + " 位角色）\n";
    if (my_rank > 0) content += "你目前第 **" + std::to_string(my_rank) + "** 名\n";
    content += "\n";
    int start = page * MAPLE_RANK_PAGE_SIZE;
    int end   = std::min(start + MAPLE_RANK_PAGE_SIZE, total);
    if (total == 0) {
        content += "-# 目前還沒有人建立角色。";
    } else {
        for (int i = start; i < end; i++) {
            auto& [lv, xp, u] = board[i];
            std::string rk = (i < 3) ? MEDALS[i] : (std::to_string(i + 1) + ".");
            content += rk + " <@" + std::to_string((uint64_t)u) + ">　**Lv." + std::to_string(lv)
                     + "**（" + std::to_string(xp) + " EXP）"
                     + (u == uid ? "　⬅ 你" : "") + "\n";
        }
    }

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xF1, 0xC4, 0x0F));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(content));
    msg.add_component_v2(container);

    dpp::component sel_row; sel_row.set_type(dpp::cot_action_row);
    dpp::component sel;
    sel.set_type(dpp::cot_selectmenu).set_id("maple_ranksel_" + uid_s).set_placeholder("選擇職業分類");
    for (auto& f : MAPLE_RANK_FILTERS)
        sel.add_select_option(dpp::select_option(f.second, f.first).set_default(f.first == filter));
    sel_row.add_component(sel);
    msg.add_component_v2(sel_row);

    // 二層篩選：選了某個一轉職業後，再用按鈕細分要看全部還是其中一個二轉分支
    if (!branches.empty()) {
        dpp::component sub_row; sub_row.set_type(dpp::cot_action_row);
        sub_row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("全部").set_id("maple_rank_" + uid_s + "_" + filter + "_all_0")
            .set_style(sub == "all" ? dpp::cos_primary : dpp::cos_secondary).set_disabled(sub == "all"));
        for (auto* b : branches)
            sub_row.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label(b->name).set_id("maple_rank_" + uid_s + "_" + filter + "_" + b->key + "_0")
                .set_style(sub == b->key ? dpp::cos_primary : dpp::cos_secondary).set_disabled(sub == b->key));
        msg.add_component_v2(sub_row);
    }

    dpp::component nav; nav.set_type(dpp::cot_action_row);
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("◀ 上一頁").set_id("maple_rank_" + uid_s + "_" + filter + "_" + sub + "_" + std::to_string(page - 1))
        .set_style(dpp::cos_secondary).set_disabled(page <= 0));
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("▶ 下一頁").set_id("maple_rank_" + uid_s + "_" + filter + "_" + sub + "_" + std::to_string(page + 1))
        .set_style(dpp::cos_secondary).set_disabled(page >= pages - 1));
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(nav);

    return msg;
}

// 魔力爪二轉後的屬性備註：冰雷線（冰雷／冰雷魔導士）化為冰雷屬性，僧侶線（僧侶／主教）化為聖屬性；
// 一轉魔法師、劍神/弓手等其他職業看到的魔力爪維持無屬性（二轉前不顯示）
static std::string maple_skill_desc_suffix(const MapleCharacter& c, const MapleSkillDef& sd) {
    if (sd.key != "magic_claw") return "";
    std::string tier2 = maple_tier2_base_job(c);
    if (tier2 == "icelightning") return "（在你的操控下化為冰魔法，屬冰）";
    if (tier2 == "priest")       return "（在你的操控下化為聖光魔法，屬聖）";
    return "";
}

static std::string maple_skill_value_text(const MapleSkillDef& sd, int level) {
    if (level <= 0) return "尚未學習";
    if (sd.type == "damage_fixed") return "固定造成 " + std::to_string((int64_t)sd.values[level-1]) + " 傷害"
                                        + (sd.hits > 1 ? "（×" + std::to_string(sd.hits) + " 下）" : "");
    if (sd.key == "bishop4_wrath") {
        double adv_pct = sd.values[level-1];
        char buf[16]; snprintf(buf, sizeof(buf), "%.3f", adv_pct / 1000.0);
        return "機制型固定傷害（不受攻擊力/爆擊/防禦影響）：冒險每一下扣怪物最大HP的 " + std::to_string((int)adv_pct)
             + "%；首領突襲/野王戰每一下扣首領最大HP的 " + std::string(buf) + "%";
    }
    if (sd.type == "damage_coef") {
        std::string t = "技能係數 " + std::to_string((int64_t)sd.values[level-1]) + "%"
                       + (sd.hits > 1 ? "（×" + std::to_string(sd.hits) + " 下）" : "");
        if (sd.key == "crusader4_burst")
            t += "，攻擊間隔額外 +" + std::to_string(maple_crusader4_burst_penalty_stages(level) * 15) + " 秒（不受下限保護）";
        if (sd.key == "crusader4_dance") t += "，攻擊間隔固定鎖定攻速階梯最快階（封頂，刷怪用）";
        return t;
    }
    if (sd.key == "bishop4_grace") {
        double v = sd.values[level-1];
        char buf[16]; snprintf(buf, sizeof(buf), "%.5f", v);
        return "每點智力增加全隊傷害 +" + std::string(buf) + "%（取隊伍裡算出來數值最高的那個人，不是取最高等級）";
    }
    if (sd.key == "bishop4_purify")
        return "若首領/野王帶有「強聖」抗性，消除這個抗性（全隊共享，誰有點都算；目前還沒有任何「強聖」首領/地圖）";
    if (sd.key == "bishop4_revive")
        return "首領突襲戰避免失敗（隊伍裡有人學就生效，一場突襲一次）：殘暴炎魔＝第一次輪盤對決中彈直接改判為獲勝；西格諾斯＝第一次猜數字猜中時傷害倍率再 ×2";
    if (sd.key == "bishop4_shield")
        return "可以跳過前 " + std::to_string(level) + " 次首領突襲的簽到，跳過後到下次真正簽到完成前，全隊首領傷害 ×1.1";
    if (sd.type == "buff_pct") {
        double v = sd.values[level-1];
        char buf[16]; snprintf(buf, sizeof(buf), "%.1f", v);
        std::string s(buf);
        if (s.size() > 2 && s.substr(s.size()-2) == ".0") s = s.substr(0, s.size()-2);
        if (sd.key == "eagle_eye")  return "爆擊率 +" + s + "%（爆擊 2 倍傷害）";
        if (sd.key == "endurance")  return "冒險休息時間 -" + s + "%";
        if (sd.key == "haste")      return "全體攻擊間隔 -" + std::to_string(v * 0.1) .substr(0,3) + " 秒";
        if (sd.key == "teleport")   return "自身攻擊間隔 -" + std::to_string(v * 0.1).substr(0,3) + " 秒";
        if (sd.key == "charge")     return "攻擊間隔 -" + s + " 秒、休息時間 -" + s + "%";
        if (sd.key == "angel_blessing") return "攻擊力 +" + s + "、爆擊率 +" + std::to_string(level * 5) + "%（全隊共享，取最高）";
        if (sd.key == "curse_assassin" || sd.key == "curse_bandit") return "首領傷害 +" + s + "%（全隊共享，取最高）";
        if (sd.key == "crusader_encourage") {
            double atk = v * 0.5;
            char abuf[16]; snprintf(abuf, sizeof(abuf), "%.1f", atk);
            std::string as(abuf);
            if (as.size() > 2 && as.substr(as.size()-2) == ".0") as = as.substr(0, as.size()-2);
            return "首領傷害 +" + s + "%、攻擊力 +" + as + "（皆全隊共享，取最高）";
        }
        if (sd.key == "mana_resist_ice") return "野外首領傷害 +" + s + "%、一般怪物傷害 +" + std::to_string(level) + "%";
        if (sd.key == "mana_boost_ice")
            return "攻擊力 +" + s + "、魔力爪技能係數 +" + std::to_string(level * 10) + "%"
                 + (level >= sd.max_level ? "、✅ 已解鎖：永久快一階攻速" : "");
        if (sd.key == "octopus_turret") return "裝備攻擊力 +" + s + "%";
        if (sd.key == "energy_boost")
            return "攻擊力 +" + s + "、休息時間 -" + s + " 秒、攻擊間隔 -" + std::to_string(v * 0.5).substr(0,3) + " 秒";
        if (sd.key == "crusader_focus") return "攻擊力 +" + s;
        if (sd.key == "knight_enchant_fire" || sd.key == "knight_enchant_ice" || sd.key == "knight_enchant_lightning") {
            std::string ename = sd.key == "knight_enchant_fire" ? "火" : sd.key == "knight_enchant_ice" ? "冰" : "雷";
            return "總傷害 +" + s + "%（不分地區）；弱" + ename + "地圖/首領額外再 +" + std::to_string(level * 5)
                 + "%，強" + ename + "地圖/首領則是 -" + std::to_string(level * 5) + "%（皆為獨立乘區，火/冰/雷/聖四選一，同時只有一個生效）";
        }
        if (sd.key == "knight4_holy_enchant") return "總傷害 +" + s + "%（不分地區）；弱聖地圖/首領額外再 +" + std::to_string(level * 5)
                 + "%（獨立乘區，火/冰/雷/聖四選一，同時只有一個生效）";
        if (sd.key == "il_wizard4_resist_hell") return "團隊共享：首領突襲/野王戰中，目標對任意屬性攻擊的倍率會往1.5倍靠近"
                 "（5級時完全鏡像翻轉到1.5封頂；沒有屬性資料的目標也會被拉到1.5倍，已經有利的屬性不會被拉差）";
        if (sd.key == "knight4_shield_mastery") return "副武器是盾牌時，額外 +" + s + "% 副武器攻擊力（算進主要輸出）";
        if (sd.key.rfind("we_", 0) == 0) return "主屬性 +" + s + "、副屬性 +" + std::to_string((int)(v/2)); // 領悟：主2副1
        if (sd.key.rfind("wq_", 0) == 0) return level >= sd.max_level ? "✅ 已解鎖：永久快一階攻速" : "滿級（5）後解鎖";
        if (sd.key == "il_wizard_thunder") return level >= sd.max_level ? "✅ 已解鎖：冰雷合擊額外多打一下" : "滿級（5）後解鎖：冰雷合擊額外多打一下";
        if (sd.key == "god_blessing") return "自己分配的能力值 +" + s + "%（無條件捨去，不含裝備等外部加成）";
        if (sd.key == "xbow_ranger4_speed") {
            int self_st = maple_final_velocity_self_stages(level);
            int team_st = maple_final_velocity_team_stages(level);
            int pen = maple_final_velocity_penalty(level);
            std::string t = "自身攻速+" + std::to_string(self_st) + "階、隊友攻速+" + std::to_string(team_st) + "階";
            if (pen > 0) t += "，但自身攻擊間隔額外+" + std::to_string(pen) + "秒";
            t += "；野王/突襲首領戰中，自身首領傷害額外 +" + std::to_string((int)(level * 6)) + "%（不與隊友共享）";
            return t;
        }
        if (sd.key == "xbow_ranger4_rest") return "現有冒險休息時間再 -" + s + "%（滿級完全移除）";
        if (sd.key == "xbow_ranger4_crit" || sd.key == "ranger4_crit")
            return "全隊（取最高等級）使用攻擊技能時，技能係數額外 +" + std::to_string(level * 6) + "%（一般冒險也生效）；爆擊傷害 +"
                 + std::to_string(level * 2) + "%（200%→" + std::to_string(200 + level*2) + "%）；爆擊機率額外 +"
                 + std::to_string(level) + "%";
        if (sd.key == "il_wizard4_freeze") return "自己使用冰屬性技能（魔力爪／冰雷合擊）時，技能係數本身額外 +" + s + "%";
        if (sd.key == "ranger4_deathmark") return "野王/突襲首領戰中，像額外的攻擊技能一樣，用 " + s + "% 係數固定多打一下（不隨主技能的下數增加）";
        if (sd.key == "ranger4_reload") return "打死怪物時，把這一下傷害的 " + s + "% 帶到下一隻怪物身上；"
                 "野王/突襲首領戰中，自身首領傷害額外 +" + std::to_string((int)(level * 2)) + "%（不與隊友共享）";
        if (sd.key == "crusader4_descent") return "野王/突襲首領戰中，首領傷害 +" + s + "%（不與隊友共享）";
        if (sd.key == "dart_kid4_taunt") { char b2[16]; snprintf(b2, sizeof(b2), "%.2f", v);
            return "冒險經驗值／金錢掉落額外 ×" + std::string(b2); }
        if (sd.key == "dart_kid4_poison" || sd.key == "dagger_kid4_sword_poison")
            return "每次攻擊時，像額外的攻擊技能一樣，用 " + s + "% 係數固定多追加一下毒傷害"
                 "（不隨主技能的下數增加，冒險／打王都有效，不吃會心之眼）";
        if (sd.key == "dart_kid4_invis") return "野王/突襲首領戰中，自身首領傷害額外 +" + s + "%（不與隊友共享）；"
                 "爆擊機率額外 +" + std::to_string(level) + "%（一般冒險也生效）";
        if (sd.key == "dagger_kid4_toxin") return "致命暗殺改為造成毒屬性傷害，技能係數額外 +" + s + "%";
        if (sd.key == "dagger_kid4_poisonplus") return "每次攻擊時，像額外的攻擊技能一樣，用 " + s + "% 係數固定多追加一下毒傷害"
                 "（不隨主技能的下數增加，冒險／打王都有效，不吃會心之眼，額外吃毒藥瓶/毒雨加成）";
        if (sd.key == "dagger_kid4_rain") { char b3[16]; snprintf(b3, sizeof(b3), "%.2f", v);
            return "使目標變成弱毒（全隊共享）；自己造成的毒屬性傷害額外 ×" + std::string(b3)
                 + "（跟毒藥瓶等其他毒屬性倍率加算、不是乘算）"; }
        return "效果 +" + s + "%";
    }
    if (sd.type == "unlock") return level >= sd.max_level ? "✅ 已解鎖" : "滿級後解鎖";
    return "";
}

// ─── 攻擊方式選擇（普通攻擊 或 已學會的攻擊技能）─────────────────────────────

static dpp::message make_maple_atktype_msg(dpp::snowflake uid) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    const MapleSkillDef* cur_sd = maple_current_atk_skill(c);

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE8, 0x7A, 0x41));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## ⚔️ 攻擊方式\n選擇冒險與戰鬥計算時使用的攻擊方式，只能選擇已經學會的攻擊技能。"));
    container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
        .set_spacing(dpp::sep_small).set_divider(true));

    auto row_for = [&](const std::string& name, const std::string& desc, bool current,
                       const std::string& skill_key, bool weapon_ok) {
        std::string text = "**" + name + "**\n" + desc;
        if (current) text += "\n✅ 目前使用中";
        else if (!weapon_ok) text += "\n🚫 武器不符，無法選用";
        return dpp::component()
            .set_type(dpp::cot_section)
            .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text))
            .set_accessory(dpp::component().set_type(dpp::cot_button)
                .set_label(current ? "使用中" : "選擇")
                .set_id("maple_atkpick_" + uid_s + "_" + skill_key)
                .set_style(current ? dpp::cos_secondary : dpp::cos_success)
                .set_disabled(current || !weapon_ok));
    };

    container.add_component_v2(row_for("🔹 普通攻擊", "基礎攻擊力，不套用任何技能係數。",
        cur_sd == nullptr, "normal", true));

    for (auto& skill_job : maple_visible_skill_jobs(c)) {
        for (auto* sd : maple_skills_for_job(skill_job)) {
            if (sd->type != "damage_fixed" && sd->type != "damage_coef") continue;
            int lvl = maple_skill_level(c, sd->key);
            if (lvl <= 0) continue; // 尚未學習，不能選
            std::string desc = "Lv." + std::to_string(lvl) + "／" + maple_skill_value_text(*sd, lvl);
            if (!sd->weapon_req.empty()) {
                std::string wr;
                for (auto& r : sd->weapon_req) wr += (wr.empty() ? "" : "／") + r;
                desc += "\n需裝備武器：**" + wr + "**";
            }
            bool wok = maple_skill_weapon_ok(c, *sd);
            container.add_component_v2(row_for(sd->name, desc, cur_sd == sd, sd->key, wok));
        }
    }
    msg.add_component_v2(container);

    // 騎士線：攻擊技能之外，另外選擇附魔屬性（火/冰/雷屬性附魔／聖光附魔，四選一，或不使用），同時只有一個生效
    if (c.job == "knight") {
        dpp::component ench;
        ench.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x5D, 0xA5, 0xE8));
        ench.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("## 🔷 附魔屬性\n除了攻擊技能，騎士還要選擇附魔屬性，五個選項只有選中的那一個會生效。"));
        ench.add_component_v2(dpp::component().set_type(dpp::cot_separator)
            .set_spacing(dpp::sep_small).set_divider(true));

        auto ench_row = [&](const std::string& name, const std::string& desc, bool current,
                            const std::string& choice_key, bool learned) {
            std::string text = "**" + name + "**\n" + desc;
            if (current) text += "\n✅ 目前使用中";
            else if (!learned) text += "\n🚫 尚未學習，無法選用";
            return dpp::component()
                .set_type(dpp::cot_section)
                .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text))
                .set_accessory(dpp::component().set_type(dpp::cot_button)
                    .set_label(current ? "使用中" : "選擇")
                    .set_id("maple_enchpick_" + uid_s + "_" + choice_key)
                    .set_style(current ? dpp::cos_secondary : dpp::cos_success)
                    .set_disabled(current || !learned));
        };

        bool none_cur = c.knight4_enchant_choice.empty();
        ench.add_component_v2(ench_row("🔹 不使用", "不套用任何附魔屬性的加成。", none_cur, "none", true));

        for (const char* key : {"knight_enchant_fire", "knight_enchant_ice", "knight_enchant_lightning", "knight4_holy_enchant"}) {
            const MapleSkillDef* sd = maple_find_skill(key);
            if (!sd) continue;
            int lvl = maple_skill_level(c, key);
            if (lvl > 0) ench.add_component_v2(ench_row(sd->name, "Lv." + std::to_string(lvl) + "／" + maple_skill_value_text(*sd, lvl),
                c.knight4_enchant_choice == key, key, true));
        }
        msg.add_component_v2(ench);
    }

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

// 0轉／1轉／2轉技能分開顯示（下拉選單切換），避免單一畫面塞太多元件被 Discord 拒收
// （曾經發生過全部塞在一起導致二轉後打不開技能畫面的問題）。tab 是要顯示的轉職層級（"0"/"1"/"2"），
// 空字串＝預設顯示玩家目前最高的轉職層級（剛二轉的人一進來就看到二轉技能）。
// 是否為四轉技能組的job key：通用的「job4」，或任何職業專屬的四轉組（目前只有 xbow_ranger4，之後每設計一個職業就加一個）
static bool maple_is_job4_group(const std::string& job) {
    static const std::set<std::string> KEYS = {"job4", "xbow_ranger4", "ranger4", "crusader4", "knight4", "il_wizard4", "bishop4", "dart_kid4", "dagger_kid4_poison", "dagger_kid4_sword"};
    return KEYS.count(job) > 0;
}
static int maple_skill_tab_of(const MapleSkillDef& sd) {
    if (sd.job == "beginner") return 0;
    if (maple_is_job4_group(sd.job)) return 4;
    if (maple_skill_is_tier3(sd)) return 3;
    return maple_skill_is_tier2(sd) ? 2 : 1;
}
static dpp::message make_maple_skill_msg(dpp::snowflake uid, const std::string& tab = "") {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);

    const MapleJobDef& j = maple_job_of(c);
    int max_tier = j.tier; // 0＝尚未轉職／1／2／3（四轉目前沒有實際職業，用 job4_stage 另外判斷）
    std::string job1_key, job2_key, job3_key;
    if (max_tier == 1) job1_key = j.key;
    else if (max_tier == 2) { job1_key = j.parent; job2_key = j.key; }
    else if (max_tier == 3) {
        job2_key = j.parent;
        job3_key = j.key;
        const MapleJobDef* j2 = maple_find_job(job2_key);
        job1_key = j2 ? j2->parent : "";
    }
    if (max_tier == 3 && c.job4_stage >= 4) max_tier = 4; // 完成四轉任務後，開放「女神祝福」分頁
    int cur_tier = max_tier;
    if (!tab.empty()) { try { cur_tier = std::stoi(tab); } catch (...) {} }
    if (cur_tier < 0 || cur_tier > max_tier) cur_tier = max_tier; // 防呆：不能選超過目前能點的轉職層級

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE8, 0x7A, 0x41));
    std::string head = "## 🌟 技能\n剩餘技能點：**" + std::to_string(maple_sp_unspent(c)) + "**";
    if (maple_beginner_sp_spent(c) < MAPLE_TIER1_UNLOCK_BEGINNER_SP)
        head += "\n🔒 初心者技能投入滿 " + std::to_string(MAPLE_TIER1_UNLOCK_BEGINNER_SP) + " 點後才能點一轉技能";
    else if (max_tier < 2)
        head += "\n🔒 轉職成二轉職業、且一轉技能投入滿 " + std::to_string(MAPLE_TIER2_UNLOCK_TIER1_SP) + " 點後才能點二轉技能";
    else if (maple_tier1_sp_spent(c) < MAPLE_TIER2_UNLOCK_TIER1_SP)
        head += "\n🔒 一轉技能投入滿 " + std::to_string(MAPLE_TIER2_UNLOCK_TIER1_SP) + " 點後才能點二轉技能";
    else if (max_tier < 3)
        head += "\n🔒 轉職成三轉職業、且二轉技能投入滿 " + std::to_string(MAPLE_TIER3_UNLOCK_TIER2_SP) + " 點後才能點三轉技能";
    else if (maple_tier2_sp_spent(c) < MAPLE_TIER3_UNLOCK_TIER2_SP)
        head += "\n🔒 二轉技能投入滿 " + std::to_string(MAPLE_TIER3_UNLOCK_TIER2_SP) + " 點後才能點三轉技能";
    else if (max_tier < 4)
        head += "\n🔒 完成四轉任務後才能點四轉技能";
    else if (maple_sp_spent(c) < MAPLE_TIER4_UNLOCK_TOTAL_SP)
        head += "\n🔒 總技能點數投入滿 " + std::to_string(MAPLE_TIER4_UNLOCK_TOTAL_SP) + " 點後才能點四轉技能";
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(head));

    // 依目前選的轉職層級（0/1/2/3）組出要顯示的技能組：
    // 0轉＝初心者技能；1轉＝一轉職業「非二轉」技能；2轉＝一轉父職業掛的共用武器技能（若有）＋二轉職業自己的技能；
    // 3轉＝三轉職業自己的技能（目前沒有共用武器技能那一套）
    std::vector<std::pair<std::string, std::vector<const MapleSkillDef*>>> show_groups;
    if (cur_tier == 0) {
        show_groups.push_back({"beginner", maple_skills_for_job("beginner")});
    } else if (cur_tier == 1) {
        std::vector<const MapleSkillDef*> keep;
        for (auto* sd : maple_skills_for_job(job1_key))
            if (!maple_skill_is_tier2(*sd)) keep.push_back(sd);
        show_groups.push_back({job1_key, keep});
    } else if (cur_tier == 2) {
        std::vector<const MapleSkillDef*> wpn_skills;
        for (auto* sd : maple_skills_for_job(job1_key))
            if (maple_skill_is_tier2(*sd)) wpn_skills.push_back(sd);
        if (!wpn_skills.empty()) show_groups.push_back({job1_key, wpn_skills});
        show_groups.push_back({job2_key, maple_skills_for_job(job2_key)});
    } else if (cur_tier == 3) {
        show_groups.push_back({job3_key, maple_skills_for_job(job3_key)});
    } else {
        show_groups.push_back({"job4", maple_skills_for_job("job4")});
        std::string k4 = maple_job4_class_key(c);
        if (!k4.empty()) show_groups.push_back({k4, maple_skills_for_job(k4)});
    }

    for (auto& [skill_job, skills] : show_groups) {
        const MapleJobDef* jd = maple_find_job(skill_job);
        std::string group_name = jd ? jd->name
                                : (skill_job == "job4" ? "四轉｜女神祝福" : "四轉｜" + maple_job4_class_name(skill_job));
        container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
            .set_spacing(dpp::sep_small).set_divider(true));
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("**── " + group_name + " ──**"));
        for (auto* sd : skills) {
            int lvl = maple_skill_level(c, sd->key);
            bool maxed = lvl >= sd->max_level;
            bool unlockable = maple_skill_unlockable(c, *sd);
            const MapleSkillBookDef* book = maple_find_skill_book(sd->key);
            int book_cap = book ? maple_skill_book_cap(c, sd->key) : sd->max_level;
            std::string text = "**" + sd->name + "** Lv." + std::to_string(lvl) + "/" + std::to_string(sd->max_level) + "\n";
            text += sd->desc + maple_skill_desc_suffix(c, *sd) + "\n";
            text += "目前：" + maple_skill_value_text(*sd, lvl);
            if (!maxed) text += "\n下一級：" + maple_skill_value_text(*sd, lvl + 1);
            if (!unlockable) {
                if (book && book_cap <= 0) {
                    const MapleItemDef* bi = maple_find_item(book->base_item);
                    text += "\n🔒 需要「" + (bi ? bi->name : book->base_item) + "」解鎖才能投點";
                } else text += "\n🔒 尚未解鎖";
            } else if (book && book_cap < sd->max_level) {
                text += "\n📖 技能書目前解鎖到 " + std::to_string(book_cap) + " 級";
            }
            bool can_add = !maxed && maple_sp_unspent(c) > 0 && unlockable;
            container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text));
            dpp::component srow; srow.set_type(dpp::cot_action_row);
            srow.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("+1").set_id("maple_skadd_" + uid_s + "_" + sd->key)
                .set_style(dpp::cos_success).set_disabled(!can_add));
            srow.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("ALL").set_id("maple_skmax_" + uid_s + "_" + sd->key)
                .set_style(dpp::cos_primary).set_disabled(!can_add));
            if (book) {
                if (book_cap <= 0) {
                    const MapleItemDef* bi = maple_find_item(book->base_item);
                    bool has_book = c.equipment.count(book->base_item) && c.equipment.at(book->base_item) > 0;
                    srow.add_component(dpp::component().set_type(dpp::cot_button)
                        .set_label("使用" + std::string(bi ? bi->name : book->base_item))
                        .set_id("maple_bookunlock_" + uid_s + "_" + sd->key)
                        .set_style(dpp::cos_secondary).set_disabled(!has_book));
                } else if (book_cap < sd->max_level && (book_cap == 10 ? !book->tier15_item.empty() : book_cap == 15 && !book->tier20_item.empty())) {
                    int target = book_cap == 10 ? 15 : 20;
                    std::string item_key = target == 15 ? book->tier15_item : book->tier20_item;
                    const MapleItemDef* bi = maple_find_item(item_key);
                    bool has_book = c.equipment.count(item_key) && c.equipment.at(item_key) > 0;
                    srow.add_component(dpp::component().set_type(dpp::cot_button)
                        .set_label("使用" + std::string(bi ? bi->name : item_key))
                        .set_id("maple_booktierup_" + uid_s + "_" + sd->key + "_" + std::to_string(target))
                        .set_style(dpp::cos_secondary).set_disabled(!has_book));
                }
            }
            container.add_component_v2(srow);
        }
    }
    msg.add_component_v2(container);

    if (max_tier >= 1) {
        dpp::component sel_row; sel_row.set_type(dpp::cot_action_row);
        dpp::component sel;
        sel.set_type(dpp::cot_selectmenu).set_id("maple_skillsel_" + uid_s).set_placeholder("選擇轉職階段");
        sel.add_select_option(dpp::select_option("0轉 初心者", "0").set_default(cur_tier == 0));
        const MapleJobDef* j1 = maple_find_job(job1_key);
        sel.add_select_option(dpp::select_option("1轉 " + (j1 ? j1->name : job1_key), "1").set_default(cur_tier == 1));
        if (max_tier >= 2) {
            const MapleJobDef* j2 = maple_find_job(job2_key);
            sel.add_select_option(dpp::select_option("2轉 " + (j2 ? j2->name : job2_key), "2").set_default(cur_tier == 2));
        }
        if (max_tier >= 3) {
            const MapleJobDef* j3 = maple_find_job(job3_key);
            sel.add_select_option(dpp::select_option("3轉 " + (j3 ? j3->name : job3_key), "3").set_default(cur_tier == 3));
        }
        if (max_tier >= 4) {
            sel.add_select_option(dpp::select_option("4轉 女神祝福", "4").set_default(cur_tier == 4));
        }
        sel_row.add_component(sel);
        msg.add_component_v2(sel_row);
    }

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🔄 重製技能點數").set_id("maple_skreset_" + uid_s).set_style(dpp::cos_danger)
        .set_disabled(c.skill_reset_used));
    msg.add_component_v2(row);

    return msg;
}

static dpp::message make_maple_skill_reset_confirm_msg(dpp::snowflake uid) {
    std::string uid_s = std::to_string((uint64_t)uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE7, 0x4C, 0x3C));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## ⚠️ 重製技能點數確認\n所有已學會的技能會全部歸零、點數全部退還重新分配，**這是你唯一一次免費重製的機會**，確定要繼續嗎？"));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("✅ 確定重製").set_id("maple_skresetok_" + uid_s).set_style(dpp::cos_danger));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("❌ 取消").set_id("maple_skresetno_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

static dpp::message make_maple_ap_msg(dpp::snowflake uid) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    int unspent = maple_unspent_ap(c);

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE8, 0x7A, 0x41));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## 🔢 能力值分配\n剩餘可分配點數：**" + std::to_string(unspent) + "**"));
    container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
        .set_spacing(dpp::sep_small).set_divider(true));

    auto stat_text = [&](const std::string& stat) {
        return dpp::component().set_type(dpp::cot_text_display)
            .set_content("**" + maple_stat_name(stat) + "**：" + maple_stat_breakdown(c, stat));
    };
    container.add_component_v2(stat_text("str"));
    container.add_component_v2(stat_text("dex"));
    container.add_component_v2(stat_text("int"));
    container.add_component_v2(stat_text("luk"));
    msg.add_component_v2(container);

    // 每項能力值一列，各給 +1／+5／+10 三顆按鈕（超過剩餘點數時實際只會加到剩餘量，不會卡住不能按）
    auto stat_btn_row = [&](const std::string& stat) {
        dpp::component r; r.set_type(dpp::cot_action_row);
        std::string nm = maple_stat_name(stat);
        for (int amt : {1, 5, 10}) {
            r.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label(nm + " +" + std::to_string(amt))
                .set_id("maple_apadd_" + uid_s + "_" + stat + "_" + std::to_string(amt))
                .set_style(dpp::cos_success).set_disabled(unspent <= 0));
        }
        return r;
    };
    msg.add_component_v2(stat_btn_row("str"));
    msg.add_component_v2(stat_btn_row("dex"));
    msg.add_component_v2(stat_btn_row("int"));
    msg.add_component_v2(stat_btn_row("luk"));

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🔄 重新配點").set_id("maple_apreset_" + uid_s).set_style(dpp::cos_danger)
        .set_disabled(c.ap_reset_used));
    msg.add_component_v2(row);

    return msg;
}

static dpp::message make_maple_ap_reset_confirm_msg(dpp::snowflake uid) {
    std::string uid_s = std::to_string((uint64_t)uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE7, 0x4C, 0x3C));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## ⚠️ 重新配點確認\n所有能力值會歸零重新分配，**這是你唯一一次重新配點的機會**，確定要繼續嗎？"));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("✅ 確定重新配點").set_id("maple_apresetok_" + uid_s).set_style(dpp::cos_danger));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("❌ 取消").set_id("maple_apresetno_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

static dpp::message make_maple_job1_select_msg(dpp::snowflake uid) {
    std::string uid_s = std::to_string((uint64_t)uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE8, 0x7A, 0x41));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## ⚡ 轉職\n選擇你的第一個職業（選擇後無法更改）："));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    for (auto* j : maple_first_jobs())
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label(j->name).set_id("maple_j1pick_" + uid_s + "_" + j->key).set_style(dpp::cos_primary));
    msg.add_component_v2(row);

    dpp::component row2; row2.set_type(dpp::cot_action_row);
    row2.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row2);

    return msg;
}

static dpp::message make_maple_equip_msg(dpp::snowflake uid) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE8, 0x7A, 0x41));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## 🎽 裝備\n武器攻擊力目前 **" + std::to_string(maple_effective_equip_atk(c)) + "**"));
    container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
        .set_spacing(dpp::sep_small).set_divider(true));

    for (auto& slot : MAPLE_SLOTS) {
        std::string key = maple_equipped_key(c, slot.key);
        auto* item = maple_find_item(key);
        const MapleEnhItem* e = maple_equipped_enh(c, slot.key);
        std::string text = "**" + slot.icon + " " + slot.name + "**：";
        if (item) {
            text += item->name;
            if (e) text += maple_enh_badge(*e, slot.key);
            if (item->atk_bonus > 0) text += "（+" + std::to_string(item->atk_bonus) + " ATK）";
            if (slot.key == "weapon")
                text += "　攻速 " + maple_atk_speed_name(item->atk_speed_sec) + "（" + std::to_string(item->atk_speed_sec) + "秒）";
            if (e && maple_enh_has_bonus(*e)) text += "\n　強化：" + maple_enh_bonus_text(*e);
        } else {
            text += "（未裝備）";
        }
        container.add_component_v2(dpp::component()
            .set_type(dpp::cot_section)
            .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text))
            .set_accessory(dpp::component().set_type(dpp::cot_button)
                .set_label("更換").set_id("maple_eqopen_" + uid_s + "_" + slot.key).set_style(dpp::cos_secondary)));
    }
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🔨 強化").set_id("maple_enhpick_" + uid_s).set_style(dpp::cos_primary));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

// 強化：部位選擇
static dpp::message make_maple_enh_pick_msg(dpp::snowflake uid) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x9B, 0x59, 0xB6));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## 🔨 強化裝備\n選擇要強化的部位（強化的是「目前穿在該部位」的裝備）"));
    container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
        .set_spacing(dpp::sep_small).set_divider(true));

    for (auto& slot : MAPLE_SLOTS) {
        std::string key = maple_equipped_key(c, slot.key);
        auto* item = maple_find_item(key);
        const MapleEnhItem* e = maple_equipped_enh(c, slot.key);
        bool canonly = item && key != "wooden_sword" && slot.key != "offhand"; // 副武器目前沒有對應卷軸可強化
        std::string text = "**" + slot.icon + " " + slot.name + "**：";
        text += item ? item->name : std::string("（未裝備）");
        if (e && e->enh_count > 0) text += " ✨+" + std::to_string(e->enh_count);
        if (canonly) {
            int used = e ? e->slots_used : 0;
            text += "　強化 " + std::to_string(used) + "/" + std::to_string(maple_enh_max_slots(slot.key, key));
        } else {
            text += "\n-# 沒有可強化的裝備";
        }
        container.add_component_v2(dpp::component()
            .set_type(dpp::cot_section)
            .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text))
            .set_accessory(dpp::component().set_type(dpp::cot_button)
                .set_label("強化").set_id("maple_enhopen_" + uid_s + "_" + slot.key)
                .set_style(dpp::cos_success).set_disabled(!canonly)));
    }
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_eq_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

// 強化：某部位可用的卷軸清單
static dpp::message make_maple_enh_msg(dpp::snowflake uid, const std::string& slot,
                                      const std::string& result = "", bool from_equip = false) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    const MapleSlotDef* sd = nullptr;
    for (auto& s : MAPLE_SLOTS) if (s.key == slot) { sd = &s; break; }
    std::string slot_name = sd ? sd->name : slot;
    std::string key = maple_equipped_key(c, slot);
    auto* item = maple_find_item(key);
    const MapleEnhItem* e = maple_equipped_enh(c, slot);

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x9B, 0x59, 0xB6));
    int max_slots = maple_enh_max_slots(slot, key);
    int used = e ? e->slots_used : 0;
    bool slots_full = used >= max_slots;
    std::string head = "## 🔨 強化 — " + slot_name + "\n";
    if (item) {
        head += "**" + item->name + "**";
        if (e && e->enh_count > 0) head += "　✨ 成功 " + std::to_string(e->enh_count) + " 次";
        head += "\n強化次數：**" + std::to_string(used) + " / " + std::to_string(max_slots) + "**";
        if (slots_full) head += "（已用完）";
        if (e && maple_enh_has_bonus(*e)) head += "\n目前累積：" + maple_enh_bonus_text(*e);
    } else {
        head += "（這個部位沒有裝備）";
    }
    if (!result.empty()) head += "\n\n" + result;
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(head));
    container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
        .set_spacing(dpp::sep_small).set_divider(true));

    bool any = false;
    bool has_fail = e && e->slots_used > e->enh_count; // 有強化失敗紀錄才能用純白／潔白卷軸
    if (item && key != "wooden_sword") {
        for (auto& s : MAPLE_SCROLLS) {
            if (!maple_scroll_applies(s, c, slot)) continue;
            int n = c.scrolls.count(s.key) ? c.scrolls.at(s.key) : 0;
            if (n <= 0) continue;
            any = true;
            std::string text = "**" + s.name + "**　×" + std::to_string(n) + "\n"
                             + "成功率 " + std::to_string(s.rate) + "%　效果："
                             + maple_scroll_effect_text(s);
            if (s.restore_slot && !has_fail) text += "\n-# 🚫 這件裝備沒有強化失敗紀錄，不能使用";
            container.add_component_v2(dpp::component()
                .set_type(dpp::cot_section)
                .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text))
                .set_accessory(dpp::component().set_type(dpp::cot_button)
                    .set_label("使用").set_id("maple_enhuse_" + uid_s + "_" + slot + (from_equip ? "_eq" : "") + "_" + s.key)
                    .set_style(dpp::cos_success).set_disabled(s.restore_slot ? !has_fail
                                                              : (slots_full && !s.is_curse_shield))));
        }
    }
    if (slots_full) {
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content(has_fail
                ? "🚫 一般卷軸的強化次數已用完，但這件裝備有強化失敗紀錄，上面的純白卷軸還是可以用來歸還次數。"
                : "🚫 這件裝備的強化次數已用完。"));
    } else if (!any) {
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("沒有可用在這個部位的卷軸。到卷軸商店購買。"));
    }
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回")
        .set_id(from_equip ? "maple_eqopen_" + uid_s + "_" + slot + "_0" : "maple_enhpick_" + uid_s)
        .set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

// 潛能：部位選擇（目前只開放副武器，其餘部位列出來但按鈕是停用的，方便之後直接開放）
static dpp::message make_maple_potential_pick_msg(dpp::snowflake uid) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    int cubes = c.equipment.count("potential_cube") ? c.equipment.at("potential_cube") : 0;

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x9B, 0x59, 0xB6));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## 🔮 潛能\n選擇要洗潛能的部位（目前開放副武器、頭盔）。每次消耗 1 顆潛能方塊，重新洗出 3 行潛能（攻擊力、屬性、BOSS傷害、攻擊間隔、冒險休息／經驗／瘋幣等詞條隨機）。\n-# 頭盔：限制等級 70 以上才能洗，洗不到攻擊力%／攻擊力／BOSS傷害／攻擊間隔。\n💎 潛能方塊：**" + std::to_string(cubes) + "** 顆"));
    container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
        .set_spacing(dpp::sep_small).set_divider(true));

    for (auto& slot : MAPLE_SLOTS) {
        std::string key = maple_equipped_key(c, slot.key);
        auto* item = maple_find_item(key);
        const MapleEnhItem* e = maple_equipped_enh(c, slot.key);
        bool open = MAPLE_POTENTIAL_SLOTS.count(slot.key) > 0;
        bool has_item = item && !key.empty() && key != "wooden_sword";
        std::string text = "**" + slot.icon + " " + slot.name + "**：";
        text += has_item ? item->name : std::string("（未裝備）");
        bool rolled = e && (e->pot1_type >= 0 || e->pot2_type >= 0 || e->pot3_type >= 0);
        if (rolled) text += "\n🔮 品質：" + std::string(MAPLE_POT_GRADE_NAME[e->pot_grade]);
        if (!open) text += "\n-# 尚未開放";
        else if (!has_item) text += "\n-# 沒有可洗潛能的裝備";
        bool helmet_low = open && has_item && slot.key == "helmet" && item->level_req < MAPLE_HELMET_POT_MIN_LEVEL;
        if (helmet_low) text += "\n-# 限制等級 " + std::to_string(MAPLE_HELMET_POT_MIN_LEVEL) + " 以上的頭盔才能洗";
        container.add_component_v2(dpp::component()
            .set_type(dpp::cot_section)
            .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text))
            .set_accessory(dpp::component().set_type(dpp::cot_button)
                .set_label("洗潛能").set_id("maple_potentialopen_" + uid_s + "_" + slot.key)
                .set_style(dpp::cos_success).set_disabled(!open || !has_item || helmet_low)));
    }
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

// 潛能：某部位的洗潛能確認畫面（result 非空時顯示上一次的結果，留在同一頁方便連續洗）
static dpp::message make_maple_potential_confirm_msg(dpp::snowflake uid, const std::string& slot,
                                                     const std::string& result = "") {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    const MapleSlotDef* sd = nullptr;
    for (auto& s : MAPLE_SLOTS) if (s.key == slot) { sd = &s; break; }
    std::string slot_name = sd ? sd->name : slot;
    std::string key = maple_equipped_key(c, slot);
    auto* item = maple_find_item(key);
    const MapleEnhItem* e = maple_equipped_enh(c, slot);
    int cubes = c.equipment.count("potential_cube") ? c.equipment.at("potential_cube") : 0;
    int adv_cubes = c.equipment.count("potential_cube_adv") ? c.equipment.at("potential_cube_adv") : 0;
    bool has_item = item && !key.empty() && key != "wooden_sword";
    bool rolled = e && (e->pot1_type >= 0 || e->pot2_type >= 0 || e->pot3_type >= 0);
    int locked = e ? maple_pot_locked_count(*e) : 0;
    int64_t coin_cost = maple_pot_coin_cost(locked);

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x9B, 0x59, 0xB6));
    std::string head = "## 🔮 洗潛能 — " + slot_name + "\n";
    if (has_item) {
        head += "**" + item->name + "**\n";
        if (rolled) {
            head += "品質：**" + std::string(MAPLE_POT_GRADE_NAME[e->pot_grade]) + "**\n";
            head += "1️⃣ " + maple_pot_line_text(e->pot1_type, e->pot1_value, e->pot1_sub) + (e->pot1_locked ? " 🔒" : "") + "\n";
            head += "2️⃣ " + maple_pot_line_text(e->pot2_type, e->pot2_value, e->pot2_sub) + (e->pot2_locked ? " 🔒" : "") + "\n";
            head += "3️⃣ " + maple_pot_line_text(e->pot3_type, e->pot3_value, e->pot3_sub) + (e->pot3_locked ? " 🔒" : "");
        } else {
            head += "目前潛能：（尚未洗過）";
        }
    } else {
        head += "這個部位沒有裝備。";
    }
    head += "\n\n💎 潛能方塊：**" + std::to_string(cubes) + "** 顆"
          + (adv_cubes > 0 ? "　🌟 高級潛能方塊：**" + std::to_string(adv_cubes) + "** 顆" : std::string())
          + "　🪙 瘋幣：**" + std::to_string(c.coins) + "**"
          + "\n這次花費：💎1 顆（或🌟1 顆）＋ 🪙" + std::to_string(coin_cost) + " 瘋幣"
            + (locked > 0 ? "（已鎖 " + std::to_string(locked) + " 行）" : "");
    head += "\n-# 💎 潛能方塊：每洗一次有機率升品質（普通→稀有 8%、稀有→史詩 4%、史詩→傳說 2%）"
            "\n-# 🌟 高級潛能方塊：品質低於史詩直接升到**史詩**；史詩→傳說 **5%**";
    if (adv_cubes > 0 && rolled && e->pot_grade >= 3)
        head += "\n-# ℹ️ 這件已經是傳說（最高），兩種方塊洗起來效果一樣";
    else if (adv_cubes > 0 && rolled && e->pot_grade == 2)
        head += "\n-# ✨ 這件是史詩：高級方塊升傳說 5%（一般方塊 2%）";
    else if (adv_cubes > 0 && has_item)
        head += "\n-# ✨ 這件目前低於史詩，用高級方塊會直接升到史詩";
    if (!result.empty()) head += "\n\n" + result;
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(head));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    bool open = MAPLE_POTENTIAL_SLOTS.count(slot) > 0;
    bool can_roll = has_item && open && cubes > 0 && c.coins >= coin_cost;
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label(cubes <= 0 ? "💎 潛能方塊不足" : (c.coins < coin_cost ? "🪙 瘋幣不足" : "✅ 洗潛能"))
        .set_id("maple_potentialok_" + uid_s + "_" + slot).set_style(dpp::cos_danger)
        .set_disabled(!can_roll));
    // 高級潛能方塊：品質直接升到史詩（史詩以上不變）再洗一次。原本那排已經5顆按鈕（Discord上限），另外放一排
    dpp::component adv_row; adv_row.set_type(dpp::cot_action_row);
    if (adv_cubes > 0)
        adv_row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label(c.coins < coin_cost ? "🪙 瘋幣不足（高級方塊）"
                       : (rolled && e->pot_grade >= 3) ? "🌟 用高級潛能方塊洗"
                       : (rolled && e->pot_grade == 2) ? "🌟 用高級潛能方塊洗（升傳說 5%）"
                       : "🌟 用高級潛能方塊洗（直接升史詩）")
            .set_id("maple_potentialadv_" + uid_s + "_" + slot).set_style(dpp::cos_success)
            .set_disabled(!(has_item && open && c.coins >= coin_cost)));
    if (rolled) {
        auto lock_btn = [&](int line, bool line_locked, int line_type) {
            bool can_toggle = line_type >= 0 && (line_locked || locked < 2); // 最多鎖2行
            row.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label((line_locked ? "🔓解鎖" : "🔒鎖定") + std::to_string(line))
                .set_id("maple_potentiallock_" + uid_s + "_" + slot + "_" + std::to_string(line))
                .set_style(line_locked ? dpp::cos_secondary : dpp::cos_primary)
                .set_disabled(!open || !can_toggle));
        };
        lock_btn(1, e->pot1_locked, e->pot1_type);
        lock_btn(2, e->pot2_locked, e->pot2_type);
        lock_btn(3, e->pot3_locked, e->pot3_type);
    }
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_potential_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    if (adv_cubes > 0) msg.add_component_v2(adv_row);

    return msg;
}

// 每頁最多幾件裝備（裸裝備＋每個強化實例各算一件）；擁有的種類/強化實例太多時分頁，
// 避免跟背包一樣塞爆 Discord 訊息的元件上限、按「更換」沒反應。
// 裝備本身（不含卷軸強化）的素質文字：攻擊力、攻速、限制、能力值。裝備選擇頁跟拍賣行共用。
static std::string maple_item_stat_text(const MapleItemDef& item) {
    std::string text;
    if (item.slot == "material") return item.desc.empty() ? "\n雜物，無法裝備" : "\n" + item.desc;
    if (item.atk_bonus > 0) text += "　⚔️+" + std::to_string(item.atk_bonus);
    if (item.slot == "weapon")
        text += "　⚡" + maple_atk_speed_name(item.atk_speed_sec) + "(" + std::to_string(item.atk_speed_sec) + "秒)";
    text += "\n限制等級 " + std::to_string(item.level_req)
          + "　限制副屬性 " + std::to_string(item.secondary_req);
    const MapleJobDef* jr = item.job_req.empty() ? nullptr : maple_find_job(item.job_req);
    if (jr) text += "　限制職業 " + jr->name;
    if (!item.offhand_wtypes.empty()) {
        std::string wr;
        for (auto& w : item.offhand_wtypes) wr += (wr.empty() ? "" : "／") + w;
        text += "　限主武器 " + wr;
    }
    if (!item.offhand_main_key.empty()) {
        const MapleItemDef* mk = maple_find_item(item.offhand_main_key);
        text += "　限主武器 " + (mk ? mk->name : item.offhand_main_key);
    }
    if (item.str_req && item.str_req == item.dex_req && item.dex_req == item.int_req && item.int_req == item.luk_req)
        text += "　需求全屬性 " + std::to_string(item.str_req);
    else {
        if (item.str_req) text += "　需求力量 " + std::to_string(item.str_req);
        if (item.dex_req) text += "　需求敏捷 " + std::to_string(item.dex_req);
        if (item.int_req) text += "　需求智力 " + std::to_string(item.int_req);
        if (item.luk_req) text += "　需求幸運 " + std::to_string(item.luk_req);
    }
    if (item.primary_coef_bonus > 0) {
        char buf[32]; snprintf(buf, sizeof(buf), "%.1f", item.primary_coef_bonus);
        text += std::string("　武器係數+") + buf;
    }
    if (item.key == "wpn_rubber_mallet") text += "\n騎士裝備時，在僧侶／祭司 ×1.5 的冒險地圖也吃得到加乘";
    if (item.key == "oh_poison_vial_120") text += "\n蝮蛇專用：毒屬性傷害額外 ×1.05（跟毒雨等其他毒屬性倍率加算、不是乘算）";
    if (item.str_bonus) text += "　力量+" + std::to_string(item.str_bonus);
    if (item.dex_bonus) text += "　敏捷+" + std::to_string(item.dex_bonus);
    if (item.int_bonus) text += "　智力+" + std::to_string(item.int_bonus);
    if (item.luk_bonus) text += "　幸運+" + std::to_string(item.luk_bonus);
    if (item.primary_generic)   text += "　主屬性+" + std::to_string(item.primary_generic);
    if (item.secondary_generic) text += "　副屬性+" + std::to_string(item.secondary_generic);
    if (!item.sellable) text += "　🚫無法售出";
    return text;
}

static const int MAPLE_EQUIP_SLOT_PAGE_SIZE = 8;

static dpp::message make_maple_equip_slot_msg(dpp::snowflake uid, const std::string& slot, int page = 0) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    const MapleSlotDef* sd = nullptr;
    for (auto& s : MAPLE_SLOTS) if (s.key == slot) { sd = &s; break; }
    std::string slot_name = sd ? sd->name : slot;
    std::string cur_key = maple_equipped_key(c, slot);

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    // 裝備欄要分開列「裸裝備」跟「每一個強化實例」——同一種類可能同時擁有好幾件不同強化結果的，
    // 不能只用「這個種類是不是已裝備」概括，不然除了裸的那份庫存被卡住選不到之外，
    // 好幾把強化程度不同的同款裝備也會只看得到其中一把，其他的完全選不到。
    auto item_common_text = [](const MapleItemDef& item) { return maple_item_stat_text(item); };
    // 先把「這一格所有可選項目」（裸裝備＋每個強化實例）收集成清單，再依頁碼切片顯示
    struct EqPickEntry { std::string text, btn_label, btn_id; bool disabled; };
    std::vector<EqPickEntry> entries;
    std::string cur_raw = maple_equipped_raw(c, slot);
    for (auto& item : MAPLE_ITEMS) {
        if (item.slot != maple_slot_item_kind(slot)) continue;
        int raw_qty = c.equipment.count(item.key) ? c.equipment.at(item.key) : 0;
        bool worn_is_raw = (cur_raw == item.key);
        std::vector<const MapleEnhItem*> enh_list;
        for (auto& e : c.enh_items) if (e.base_key == item.key) enh_list.push_back(&e);
        if (raw_qty <= 0 && !worn_is_raw && enh_list.empty()) continue; // 完全沒有這種裝備就跳過
        bool eligible = maple_meets_requirement(c, item, slot);

        // 裸裝備那一行：有庫存、或正穿著裸的（庫存=0但穿著）才顯示
        if (raw_qty > 0 || worn_is_raw) {
            std::string text = "**" + item.name + "**" + (raw_qty > 0 ? "　×" + std::to_string(raw_qty) : "")
                              + item_common_text(item);
            entries.push_back({text, worn_is_raw ? "已裝備" : "裝備",
                                "maple_eqpickraw_" + uid_s + "_" + slot + "_" + item.key,
                                worn_is_raw || !eligible});
        }
        // 每一個強化實例各自一行（不管有沒有穿著）
        for (auto* e : enh_list) {
            bool worn = maple_enh_is_equipped(c, e->id);
            std::string text = "**" + item.name + "**" + maple_enh_badge(*e, slot) + item_common_text(item);
            if (maple_enh_has_bonus(*e)) text += "\n強化：" + maple_enh_bonus_text(*e);
            entries.push_back({text, worn ? "已裝備" : "裝備",
                                "maple_eqpickenh_" + uid_s + "_" + slot + "_" + std::to_string(e->id),
                                worn || !eligible});
        }
    }

    int total = (int)entries.size();
    int pages = std::max(1, (total + MAPLE_EQUIP_SLOT_PAGE_SIZE - 1) / MAPLE_EQUIP_SLOT_PAGE_SIZE);
    if (page < 0) page = 0;
    if (page >= pages) page = pages - 1;
    int start = page * MAPLE_EQUIP_SLOT_PAGE_SIZE;
    int end   = std::min(start + MAPLE_EQUIP_SLOT_PAGE_SIZE, total);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE8, 0x7A, 0x41));
    std::string head = "## 🔄 更換" + slot_name;
    if (pages > 1) head += "　（第 " + std::to_string(page + 1) + "/" + std::to_string(pages) + " 頁）";
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(head));
    container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
        .set_spacing(dpp::sep_small).set_divider(true));

    if (total == 0) {
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("目前沒有擁有的" + slot_name + "，去裝備商店購買。"));
    }
    for (int i = start; i < end; i++) {
        auto& en = entries[i];
        container.add_component_v2(dpp::component()
            .set_type(dpp::cot_section)
            .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(en.text))
            .set_accessory(dpp::component().set_type(dpp::cot_button)
                .set_label(en.btn_label).set_id(en.btn_id)
                .set_style(en.btn_label == "已裝備" ? dpp::cos_secondary : dpp::cos_success)
                .set_disabled(en.disabled)));
    }
    // 卸下（非武器；武器的「卸下」＝換回新手木劍）
    bool has_something = !cur_key.empty() && cur_key != "wooden_sword";
    if (has_something) {
        container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
            .set_spacing(dpp::sep_small).set_divider(true));
        container.add_component_v2(dpp::component()
            .set_type(dpp::cot_section)
            .add_component_v2(dpp::component().set_type(dpp::cot_text_display)
                .set_content(slot == "weapon" ? "換回 **新手木劍**" : "卸下目前的" + slot_name + "（放回背包）"))
            .set_accessory(dpp::component().set_type(dpp::cot_button)
                .set_label("卸下").set_id("maple_equnequip_" + uid_s + "_" + slot).set_style(dpp::cos_danger)));
    }
    msg.add_component_v2(container);

    if (pages > 1) {
        dpp::component nav; nav.set_type(dpp::cot_action_row);
        nav.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("◀ 上一頁").set_id("maple_eqopen_" + uid_s + "_" + slot + "_" + std::to_string(page - 1))
            .set_style(dpp::cos_secondary).set_disabled(page <= 0));
        nav.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("▶ 下一頁").set_id("maple_eqopen_" + uid_s + "_" + slot + "_" + std::to_string(page + 1))
            .set_style(dpp::cos_secondary).set_disabled(page >= pages - 1));
        msg.add_component_v2(nav);
    }

    dpp::component row; row.set_type(dpp::cot_action_row);
    if (has_something) {
        // 結尾加 _eq 標記是從「更換裝備」頁面進來的，強化頁的「返回」要回這裡而不是強化的部位選擇頁
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("🔧 強化").set_id("maple_enhopen_" + uid_s + "_" + slot + "_eq").set_style(dpp::cos_primary));
    }
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_eq_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

static dpp::message make_maple_job2_select_msg(dpp::snowflake uid) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE8, 0x7A, 0x41));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## ⚡ 二轉\n選擇你的第二個職業（選擇後無法更改）："));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    for (auto* j : maple_second_jobs(c.job))
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label(j->name).set_id("maple_j2pick_" + uid_s + "_" + j->key).set_style(dpp::cos_primary));
    msg.add_component_v2(row);

    dpp::component row2; row2.set_type(dpp::cot_action_row);
    row2.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row2);

    return msg;
}

static dpp::message make_maple_job3_select_msg(dpp::snowflake uid) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE8, 0x7A, 0x41));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## ⚡ 三轉\n選擇你的第三個職業（選擇後無法更改）："));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    for (auto* j : maple_third_jobs(c.job))
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label(j->name).set_id("maple_j3pick_" + uid_s + "_" + j->key).set_style(dpp::cos_primary));
    msg.add_component_v2(row);

    dpp::component row2; row2.set_type(dpp::cot_action_row);
    row2.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row2);

    return msg;
}

// 四轉任務第三階段：女神使徒收取的費用（瘋幣）
static const int64_t MAPLE_JOB4_APOSTLE_FEE = 5000000;

// 四轉任務：依目前進度顯示對應階段；沒有道具的按鈕顯示「上交????」且無法按
// apostle＝第三階段按了「拜訪女神使徒」之後的畫面
static dpp::message make_maple_job4_quest_msg(dpp::snowflake uid, bool apostle = false) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    auto has = [&](const std::string& key) {
        auto it = c.equipment.find(key);
        return it != c.equipment.end() && it->second > 0;
    };
    auto item_name = [&](const std::string& key) {
        const MapleItemDef* it = maple_find_item(key);
        return it ? it->name : key;
    };

    std::string text = "## ⚡ 四轉任務";
    std::vector<std::string> needs;
    std::string image_path;
    if (c.job4_stage <= 0) {
        text += "　第一階段\n你來到女神祭壇尋求未來的指引，但卻發現這次女神並未像以前一樣回應你的請求。\n"
                "這幾天的晚上，你輾轉反側，頭痛欲裂，似乎需要一些保暖衣物";
        needs = {"etc_hunter_hat"};
        image_path = "assets/job4/stage1.png";
    } else if (c.job4_stage == 1) {
        text += "　第二階段\n有了足夠的溫暖後，你居然在夢中見到了女神，祂提示你並不是不想要幫助你，"
                "而是你的力量已到達上限，需要一些媒介幫助你突破...";
        needs = maple_job4_mediums(c.job);
        if (needs.size() > 1) {
            text += "\n\n⚠️ **請謹慎選擇**：上交不同的媒介會導致不同的轉職結果"
                    "\n-# 若選擇１按鈕，將踏入毒霧；若選擇２按鈕，將步入闇夜";
        }
        image_path = "assets/job4/stage2.png";
    } else if (c.job4_stage == 2 && !apostle) {
        text += "　第三階段\n你將「" + item_name(c.job4_medium) + "」獻給了女神，感覺體內的力量開始產生變化...\n\n"
                "你雖然知道接下來要走上哪條道路，但卻不知道該如何使用它的力量....但或許某個人會知道該如何使用它的力量?";
    } else if (c.job4_stage == 2) {
        text += "　第三階段\n女神使徒知道了你的來意，但是做為每款遊戲都會出現的貪官汙吏，"
                "他需要先跟你收取五百萬的費用才告訴你接下來該怎麼做";
        image_path = "assets/job4/stage3b.png";
    } else if (c.job4_stage == 3) {
        text += "　第四階段\n你終於知道要用甚麼去萃取出介質上的力量，你需要的是方塊濃縮液!!!!";
        needs = {"etc_cube_essence"};
        image_path = "assets/job4/stage4.png";
    } else {
        auto [power, result] = maple_job4_result(c.job, c.job4_medium);
        text += "\n你將方塊濃縮液交了出去...神官將女神調配好的能力液交給你，一口喝下，"
                "感受到**" + power + "之力**由內到外誕生，恭喜轉職成為 **" + result + "** ! !";
    }

    std::string thumb = attach_local_image(msg, image_path);
    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE8, 0x7A, 0x41));
    container.add_component_v2(v2_section(text, thumb));
    msg.add_component_v2(container);

    if (!needs.empty()) {
        dpp::component row; row.set_type(dpp::cot_action_row);
        int n = 0;
        for (auto& key : needs) {
            if (has(key))
                row.add_component(dpp::component().set_type(dpp::cot_button)
                    .set_label("上交" + item_name(key))
                    .set_id("maple_j4give_" + uid_s + "_" + std::to_string(c.job4_stage) + "_" + key)
                    .set_style(dpp::cos_primary));
            else
                row.add_component(dpp::component().set_type(dpp::cot_button)
                    .set_label("上交????").set_id("maple_j4none_" + uid_s + "_" + std::to_string(n))
                    .set_style(dpp::cos_secondary).set_disabled(true));
            n++;
        }
        msg.add_component_v2(row);
    }
    if (c.job4_stage == 2) {
        dpp::component row; row.set_type(dpp::cot_action_row);
        if (!apostle) {
            row.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("拜訪女神使徒").set_id("maple_j4visit_" + uid_s).set_style(dpp::cos_primary));
        } else if (c.coins >= MAPLE_JOB4_APOSTLE_FEE) {
            row.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("上交瘋幣五百萬").set_id("maple_j4pay_" + uid_s + "_2").set_style(dpp::cos_primary));
        } else {
            row.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("上交 " + std::to_string(c.coins) + "/" + std::to_string(MAPLE_JOB4_APOSTLE_FEE))
                .set_id("maple_j4none_" + uid_s + "_pay").set_style(dpp::cos_secondary).set_disabled(true));
        }
        msg.add_component_v2(row);
    }

    dpp::component row2; row2.set_type(dpp::cot_action_row);
    if (apostle)
        row2.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("↩ 返回").set_id("maple_j4open_" + uid_s).set_style(dpp::cos_secondary));
    else
        row2.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row2);
    return msg;
}

static std::string maple_fmt_duration(int64_t seconds) {
    int64_t m = seconds / 60;
    int64_t h = m / 60;
    m %= 60;
    if (h > 0) return std::to_string(h) + " 小時 " + std::to_string(m) + " 分鐘";
    return std::to_string(m) + " 分鐘";
}
// 只取整數小時部分（分鐘捨去），用於需要「打滿XX小時」這種門檻顯示，不細算分鐘
static std::string maple_fmt_hours_only(int64_t seconds) {
    return std::to_string(seconds / 3600) + " 小時";
}

// 冒險區域用等級區間分頁：1~30 / 31~60 / 61~90 / 91~120 / 121~150
struct MapleAdvBracketDef { int lo, hi; std::string label; };
static const std::vector<MapleAdvBracketDef> MAPLE_ADV_BRACKETS = {
    {1,   30,  "Lv 1~30"},
    {31,  60,  "Lv 31~60"},
    {61,  90,  "Lv 61~90"},
    {91,  120, "Lv 91~120"},
    {121, 150, "Lv 121~150"},
    {151, 9999, "Lv 151~"},
};
static int maple_adv_bracket_of_level(int lvl) {
    for (size_t i = 0; i < MAPLE_ADV_BRACKETS.size(); i++)
        if (lvl >= MAPLE_ADV_BRACKETS[i].lo && lvl <= MAPLE_ADV_BRACKETS[i].hi) return (int)i;
    return (int)MAPLE_ADV_BRACKETS.size() - 1;
}
// 預設要顯示哪個區間：玩家正在冒險就用那個區域所在的區間，否則用上次瀏覽的區間，都沒有才用第一個
static int maple_adv_default_bracket(const MapleCharacter& c) {
    if (maple_is_adventuring(c)) {
        const MapleAdvRegionDef* r = maple_find_adv_region(c.adv_region);
        if (r) return maple_adv_bracket_of_level(r->suggested_level);
    }
    if (c.adv_last_bracket >= 0 && c.adv_last_bracket < (int)MAPLE_ADV_BRACKETS.size())
        return c.adv_last_bracket;
    return 0;
}

static dpp::message make_maple_adv_region_list_msg(dpp::snowflake uid, int bracket = -1) {
    MapleCharacter c = maple_get_or_create(uid);
    if (bracket < 0 || bracket >= (int)MAPLE_ADV_BRACKETS.size())
        bracket = maple_adv_default_bracket(c);
    std::string uid_s = std::to_string((uint64_t)uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x2E, 0xCC, 0x71));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## 🗺️ 冒險\n攻擊間隔取決於武器攻速，建議等級僅供參考、未達也能進入。\n"
                     "-# 📈 預估收益依你目前的裝備、技能、假人與加成計算（含經驗活動），實際會因隨機浮動略有差異"));
    container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
        .set_spacing(dpp::sep_small).set_divider(true));
    msg.add_component_v2(container);

    // 下拉選單：等級區間
    {
        dpp::component sel_row; sel_row.set_type(dpp::cot_action_row);
        dpp::component sel;
        sel.set_type(dpp::cot_selectmenu).set_id("maple_advbracket_" + uid_s)
            .set_placeholder("選擇等級區間");
        for (size_t i = 0; i < MAPLE_ADV_BRACKETS.size(); i++)
            sel.add_select_option(dpp::select_option(MAPLE_ADV_BRACKETS[i].label, std::to_string(i))
                .set_default((int)i == bracket));
        sel_row.add_component(sel);
        msg.add_component_v2(sel_row);
    }

    dpp::component list;
    list.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x2E, 0xCC, 0x71));
    bool any = false;
    for (auto& r : MAPLE_ADV_REGIONS) {
        if (maple_adv_bracket_of_level(r.suggested_level) != bracket) continue;
        any = true;
        std::string text = "**" + r.name + "**　建議 Lv. " + std::to_string(r.suggested_level) + "~";
        if (!r.open) text += "　🚧尚未開放";
        else {
            text += "\n" + r.monster.name + "：" + std::to_string(r.monster.hp) + " HP　"
                  + std::to_string(r.monster.exp) + " EXP　"
                  + std::to_string(r.monster.coin_min) + "~" + std::to_string(r.monster.coin_max) + " 幣"
                  + (r.monster.def > 0 ? ("　🛡️" + std::to_string(r.monster.def)) : "");
            if (!r.bonus_jobs.empty())
                text += "　✨" + maple_region_bonus_label(r.bonus_jobs, r.bonus_mult) + " 攻擊力×" + std::to_string(r.bonus_mult).substr(0, 3);
            if (r.all_dmg_mult != 1.0) text += "　⚠️ 所有人傷害×" + maple_fmt_num(r.all_dmg_mult);
            {   // 預估收益（跟進入後的預覽頁同一套算法）
                double kph, eph, cph;
                maple_adv_estimate(c, r, kph, eph, cph);
                text += "\n📈 預估每小時：✨ 經驗 **" + std::to_string((int64_t)llround(eph)) + "**　🪙 瘋幣 **"
                      + std::to_string((int64_t)llround(cph)) + "**";
                if (maple_adv_underlevel_mult(c, r) < 1.0) text += "　⚠️等級落差";
            }
            if (!r.long_drop_key.empty()) if (const MapleItemDef* ld = maple_find_item(r.long_drop_key))
                text += "\n🎁 需打滿 " + maple_fmt_hours_only(r.long_drop_secs) + " 才機率掉落「" + ld->name + "」";
            if (!r.book_drops.empty()) {
                text += "\n📖（至少需打滿1小時）可能掉落技能書：";
                bool first = true;
                for (auto& [item_key, pct_per_hour] : r.book_drops) {
                    const MapleItemDef* bi = maple_find_item(item_key);
                    text += (first ? "" : "、") + (bi ? bi->name : item_key);
                    first = false;
                }
            }
        }
        list.add_component_v2(dpp::component()
            .set_type(dpp::cot_section)
            .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text))
            .set_accessory(dpp::component().set_type(dpp::cot_button)
                .set_label(r.open ? "進入" : "尚未開放")
                .set_id("maple_advopen_" + uid_s + "_" + r.key)
                .set_style(r.open ? dpp::cos_success : dpp::cos_secondary)
                .set_disabled(!r.open)));
    }
    if (!any) {
        list.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("這個等級區間還沒有開放的區域。"));
    }
    msg.add_component_v2(list);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

// 假人夥伴：選擇要租借哪個buff（冒險時給自己用；突襲首領時隊長可選擇帶上假人頂替一個位置，提供同一個buff給全隊）
static dpp::message make_maple_companion_msg(dpp::snowflake uid, const std::string& result = "") {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x95, 0xA5, 0xA6));
    std::string head = "## 👻 假人夥伴\n冒險時可以租借其中一個buff給自己；突襲首領房間則是隊長可以選擇帶上假人頂替一個位置，"
                        "假人會提供同一個buff給全隊，自己的輸出是隊上其他真人最低DPS的80%。\n"
                        "⚠️ 假人的buff在**野外首領沒有效果**。\n"
                        "每個buff要**各自購買**，買了之後那個buff **7天內**可以隨時切換使用；沒買過的buff要另外購買。"
                        "點使用中的buff＝付費續租7天。\n🪙 瘋幣：" + std::to_string(c.coins);
    const MapleCompanionBuffDef* active = maple_companion_active(c);
    time_t now = time(nullptr);
    auto days_left_of = [&](const std::string& key) {
        return std::max<int64_t>(0, (maple_companion_owned_until(c, key) - now + 86399) / 86400);
    };
    if (active) {
        head += "\n目前使用：**" + active->name + "**";
    } else if (!c.companion_buff.empty() && maple_companion_owns(c, c.companion_buff)) {
        head += "\n目前使用的buff你的職業用不了，請切換其他buff。";
    } else if (!c.companion_buff.empty()) {
        const MapleCompanionBuffDef* old = maple_find_companion_buff(c.companion_buff);
        head += "\n使用中的「" + (old ? old->name : c.companion_buff) + "」已經到期了。";
    } else {
        head += "\n目前沒有使用假人。";
    }
    if (!result.empty()) head += "\n\n" + result;
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(head));
    container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
        .set_spacing(dpp::sep_small).set_divider(true));

    for (auto& b : MAPLE_COMPANION_BUFFS) {
        bool allowed = maple_companion_buff_allowed(c, b.key);
        bool owned = maple_companion_owns(c, b.key);
        bool is_active = owned && c.companion_buff == b.key;
        bool is_switch = owned && !is_active; // 已購買、還沒到期：免費切換
        std::string text = "**" + b.name + "**：" + b.desc + "\n🪙 " + std::to_string(b.price) + " 瘋幣／7天";
        if (owned) text += "　📦已購買，剩餘約 " + std::to_string(days_left_of(b.key)) + " 天";
        if (is_active) text += "　✅使用中";
        int min_lv = maple_companion_min_level(b.key);
        bool lv_ok = c.level >= min_lv;
        if (min_lv > 0)
            text += std::string("\n") + (lv_ok ? "-# ✅ " : "-# 🔒 ") + "使用等級限制：Lv. " + std::to_string(min_lv) + " 以上"
                  + (lv_ok ? "" : "（你目前 Lv. " + std::to_string(c.level) + "）");
        if (b.mage_only && maple_base_job(c) != "mage")
            text += "\n-# 只有法師系（冰雷／僧侶／冰雷魔導士／祭司）可以租借";
        bool afford = c.coins >= b.price || maple_companion_is_free(uid);
        container.add_component_v2(dpp::component()
            .set_type(dpp::cot_section)
            .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text))
            .set_accessory(dpp::component().set_type(dpp::cot_button)
                .set_label(is_active ? "續租" : is_switch ? "切換" : "購買")
                .set_id("maple_companionset_" + uid_s + "_" + b.key)
                .set_style(is_switch ? dpp::cos_primary : dpp::cos_success)
                .set_disabled(!allowed || (!is_switch && !afford))));
    }
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("⏸ 暫停使用").set_id("maple_companionclear_" + uid_s)
        .set_style(dpp::cos_secondary).set_disabled(c.companion_buff.empty()));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

static dpp::message make_maple_adv_preview_msg(dpp::snowflake uid, const std::string& region_key) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    const MapleAdvRegionDef* region = maple_find_adv_region(region_key);

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    std::string content;
    if (!region || !region->open) {
        content = "## 🚧 尚未開放\n這個區域還沒有開放。";
    } else {
        double kph, eph, cph;
        maple_adv_estimate(c, *region, kph, eph, cph);
        content = "## 🗺️ " + region->name + "\n";
        content += "怪物：**" + region->monster.name + "**　" + std::to_string(region->monster.hp) + " HP　"
                 + std::to_string(region->monster.exp) + " EXP　"
                 + std::to_string(region->monster.coin_min) + "~" + std::to_string(region->monster.coin_max) + " 幣"
                 + (region->monster.def > 0 ? ("　🛡️防禦 " + std::to_string(region->monster.def)) : "") + "\n";
        if (!region->bonus_jobs.empty())
            content += "✨ " + maple_region_bonus_label(region->bonus_jobs, region->bonus_mult) + " 在這張圖攻擊力 ×"
                     + std::to_string(region->bonus_mult).substr(0, 3) + "\n";
        if (region->all_dmg_mult != 1.0) content += "⚠️ 所有人在這張圖傷害 ×" + maple_fmt_num(region->all_dmg_mult) + "\n";
        if (!region->long_drop_key.empty()) if (const MapleItemDef* ld = maple_find_item(region->long_drop_key))
            content += "🎁 需打滿 **" + maple_fmt_hours_only(region->long_drop_secs) + "** 才機率掉落「" + ld->name + "」\n";
        if (!region->book_drops.empty()) {
            content += "📖（至少需打滿1小時）可能掉落技能書：";
            bool first = true;
            for (auto& [item_key, pct_per_hour] : region->book_drops) {
                const MapleItemDef* bi = maple_find_item(item_key);
                content += (first ? "" : "、") + (bi ? bi->name : item_key);
                first = false;
            }
            content += "\n";
        }
        {
            double ul = maple_adv_underlevel_mult(c, *region);
            if (ul < 1.0)
                content += "⚠️ 等級落差過大（低於建議等級 5 級以上），傷害 ×"
                         + std::to_string((int)llround(ul * 100)) + "%\n";
        }
        content += "\n";
        content += "**預估收益（每小時）**\n";
        content += "✨ 經驗值：約 **" + std::to_string((int64_t)llround(eph)) + "**";
        if (maple_exp_mult(c) > 1.0)
            content += "　🔰（未滿 " + std::to_string(MAPLE_ROOKIE_EXP_LEVEL) + " 級升級只要 1/"
                     + std::to_string((int)MAPLE_ROOKIE_EXP_MULT) + " 經驗）";
        if (maple_exp_event_mult_for(c) > 1.0)
            content += "　🔥（活動中 ×" + maple_fmt_num(maple_exp_event_mult_for(c)) + "）";
        content += "\n";
        content += "🪙 瘋幣：約 **" + std::to_string((int64_t)llround(cph)) + "**\n";
        content += "-# 依目前攻擊力平均值估算（每擊殺 1 隻後休息 "
                 + std::to_string(maple_eff_rest_sec(c)) + " 秒），實際會因隨機浮動而略有差異";
    }

    std::string monster_thumb = (region && region->open) ? attach_local_image(msg, region->monster.image_url) : "";
    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x2E, 0xCC, 0x71));
    container.add_component_v2(v2_section(content, monster_thumb));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    if (region && region->open) {
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("▶️ 開始冒險").set_id("maple_advstart_" + uid_s + "_" + region_key).set_style(dpp::cos_success));
    }
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_adv_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

static dpp::message make_maple_adv_status_msg(dpp::snowflake uid) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    const MapleAdvRegionDef* region = maple_find_adv_region(c.adv_region);

    int64_t exp_now, coins_now, secs;
    maple_adv_progress(c, exp_now, coins_now, secs);
    int64_t kills = 0, spk = 0;
    if (region) {
        spk = maple_adv_seconds_per_kill(c, *region);
        kills = maple_adv_kills_done(c, *region, secs);
    }

    std::string content = "## 🗺️ 冒險中 — " + (region ? region->name : c.adv_region) + "\n";
    content += "已經過 **" + maple_fmt_duration(secs) + "**\n";
    if (region)
        content += "每隻約 **" + std::to_string(spk) + " 秒**（含擊殺後休息 "
                 + std::to_string(maple_eff_rest_sec(c)) + " 秒）— " + region->monster.name + "\n";
    content += "\n**目前累積**\n";
    content += "🗡️ 已擊殺 **" + std::to_string(kills) + "** 隻\n";
    content += "✨ 經驗值 +**" + std::to_string(exp_now) + "**\n";
    content += "🪙 瘋幣 +**" + std::to_string(coins_now) + "**\n";
    content += "-# 還在打的那隻不算，殺滿才有收益。冒險期間無法調整裝備與能力值";

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    std::string monster_thumb = region ? attach_local_image(msg, region->monster.image_url) : "";
    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x2E, 0xCC, 0x71));
    container.add_component_v2(v2_section(content, monster_thumb));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🔄 刷新").set_id("maple_advstatus_" + uid_s).set_style(dpp::cos_secondary));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("✅ 結算").set_id("maple_advsettle_" + uid_s).set_style(dpp::cos_success));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

static dpp::message make_maple_adv_cancel_confirm_msg(dpp::snowflake uid) {
    std::string uid_s = std::to_string((uint64_t)uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE7, 0x4C, 0x3C));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## ⚠️ 確認取消冒險\n目前累積的經驗值與瘋幣都不會保留，確定要取消嗎？"));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("✅ 確定取消").set_id("maple_advcancelok_" + uid_s).set_style(dpp::cos_danger));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("❌ 返回").set_id("maple_advstatus_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

// 冒險中想做冒險時不能做的事（換裝、配點、強化…）→ 詢問要不要先結束冒險再做
// 按「結束冒險並…」會照常結算目前的經驗／瘋幣，然後直接執行原本想做的事
static dpp::message make_maple_adv_endfor_msg(dpp::snowflake uid, const MapleCharacter& c, const std::string& action) {
    std::string uid_s = std::to_string((uint64_t)uid);
    int64_t exp_gain = 0, coin_gain = 0, secs = 0;
    maple_adv_progress(c, exp_gain, coin_gain, secs);
    const MapleAdvRegionDef* region = maple_find_adv_region(c.adv_region);
    std::string region_name = region ? region->name : c.adv_region;

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xF3, 0x9C, 0x12));
    std::string content = "## 🗺️ 你正在冒險中\n要先結束冒險，才能**" + action + "**。\n\n";
    content += "目前在 **" + region_name + "** 冒險了 **" + maple_fmt_duration(secs) + "**，結束時會照常結算：\n";
    content += "✨ 經驗值 +**" + std::to_string(exp_gain) + "**\n";
    content += "🪙 瘋幣 +**" + std::to_string(coin_gain) + "**\n\n";
    content += "要結束冒險並" + action + "嗎？";
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(content));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    std::string label = "✅ 結束冒險並" + action;
    if (label.size() > 75) label = "✅ 結束冒險並繼續";
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label(label).set_id("maple_advendfor_" + uid_s).set_style(dpp::cos_success));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🗺️ 繼續冒險").set_id("maple_advstatus_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

static dpp::message make_maple_adv_settle_msg(dpp::snowflake uid, const std::string& region_name,
                                              int64_t exp_gain, int64_t coin_gain, int64_t secs, int level_ups,
                                              const std::string& faction_name = "", int64_t faction_exp_gained = 0,
                                              const std::string& bonus_drop = "") {
    std::string uid_s = std::to_string((uint64_t)uid);
    std::string content = "## ✅ 冒險結算\n在 **" + region_name + "** 冒險了 **" + maple_fmt_duration(secs) + "**\n\n";
    content += "✨ 獲得經驗值 +**" + std::to_string(exp_gain) + "**\n";
    content += "🪙 獲得瘋幣 +**" + std::to_string(coin_gain) + "**\n";
    if (level_ups > 0) content += "\n🆙 **升級！** 連升 **" + std::to_string(level_ups) + "** 級！";
    if (faction_exp_gained > 0) content += "\n🏳️ 陣營「" + faction_name + "」+**" + std::to_string(faction_exp_gained) + "** 經驗";
    if (!bonus_drop.empty()) content += "\n🎁 獲得 **" + bonus_drop + "** ×1";

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x2E, 0xCC, 0x71));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(content));

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🗺️ 返回冒險").set_id("maple_adv_" + uid_s).set_style(dpp::cos_primary));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🍁 養成").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🏠 大廳").set_id("lobby_main_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

// 冒險入口：有進行中的冒險就顯示狀態，否則顯示區域列表
static dpp::message make_maple_adventure_msg(dpp::snowflake uid) {
    MapleCharacter c = maple_get_or_create(uid);
    if (maple_is_adventuring(c)) return make_maple_adv_status_msg(uid);
    return make_maple_adv_region_list_msg(uid);
}

// ─── 野外首領：畫面 ───────────────────────────────────────────────────────────

// 每頁最多幾隻：每隻首領佔 3 個元件（區塊＋文字＋按鈕），Discord 一則訊息上限 40 個元件
static const int MAPLE_WB_LIST_PAGE_SIZE = 8;

// 探索型隱藏王群組：列表上只顯示一個「探索」入口，花1分鐘後隨機進入其中一個隱藏頻道
// （例：夜市徒步區7／7-1＝黑輪王，克雷塞爾莊園1／2＝克雷塞爾）
struct MapleWbExploreGroup {
    std::string key, label;              // key 給按鈕用；label 含 icon，顯示用
    std::string desc;                    // 列表上、還沒探索時的介紹句
    std::string waiting;                 // 倒數中顯示的句子（後面會接「還要約 N 秒。」）
    std::vector<std::string> region_keys; // 這個群組底下的隱藏頻道（各自獨立重生/擊殺數）
};
static const std::vector<MapleWbExploreGroup> MAPLE_WB_EXPLORE_GROUPS = {
    {"night_market", "🌙 夜市徒步區",
     "巷弄深處似乎藏著什麼，走進去探索看看...（花費 1 分鐘，隨機進入其中一條巷子）",
     "正在巷弄裡探索...",
     {"night_market7", "night_market7_1"}},
    {"kressel_estate", "🏰 克雷塞爾莊園",
     "莊園深處似乎藏著什麼，走進去探索看看...（花費 1 分鐘，隨機進入其中一棟莊園）",
     "正在莊園裡探索...",
     {"kressel_manor1", "kressel_manor2"}},
};
static const MapleWbExploreGroup* maple_wb_explore_group_by_key(const std::string& key) {
    for (auto& g : MAPLE_WB_EXPLORE_GROUPS) if (g.key == key) return &g;
    return nullptr;
}
static const MapleWbExploreGroup* maple_wb_explore_group_for_region(const std::string& region_key) {
    for (auto& g : MAPLE_WB_EXPLORE_GROUPS)
        if (std::find(g.region_keys.begin(), g.region_keys.end(), region_key) != g.region_keys.end()) return &g;
    return nullptr;
}

// 列表要顯示的「一列」：正常區域直接指向 MAPLE_WB_REGIONS 的元素；探索群組是合併其底下隱藏頻道的單一入口
struct MapleWbListRow { const MapleWbRegionDef* region; int explore_group = -1; };
static std::vector<MapleWbListRow> maple_wb_list_rows() {
    std::vector<MapleWbListRow> rows;
    std::vector<bool> added(MAPLE_WB_EXPLORE_GROUPS.size(), false);
    for (auto& r : MAPLE_WB_REGIONS) {
        if (r.hidden_in_list) {
            for (size_t gi = 0; gi < MAPLE_WB_EXPLORE_GROUPS.size(); gi++) {
                auto& g = MAPLE_WB_EXPLORE_GROUPS[gi];
                if (std::find(g.region_keys.begin(), g.region_keys.end(), r.key) == g.region_keys.end()) continue;
                if (!added[gi]) { rows.push_back({nullptr, (int)gi}); added[gi] = true; }
                break;
            }
            continue;
        }
        rows.push_back({&r, -1});
    }
    return rows;
}

// gid≠0：本伺服器版（每個區域 key 接上 @gid，名額 ÷3 無條件進位）
static dpp::message make_maple_wb_region_list_msg(dpp::snowflake uid, int page = 0, uint64_t gid = 0) {
    std::string uid_s = std::to_string((uint64_t)uid);
    time_t now = time(nullptr);
    auto SK = [gid](const std::string& base) { return maple_wb_scoped_key(base, gid); };
    std::string page_prefix = gid ? "maple_wbsrv_" : "maple_wbrefresh_";
    std::vector<MapleWbListRow> rows = maple_wb_list_rows();
    int total = (int)rows.size();
    int pages = std::max(1, (total + MAPLE_WB_LIST_PAGE_SIZE - 1) / MAPLE_WB_LIST_PAGE_SIZE);
    page = std::max(0, std::min(page, pages - 1));

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE7, 0x4C, 0x3C));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content((gid ? std::string("## 🏠 本伺服器野外首領\n只有這個伺服器的人能挑戰，跟全服首領分開重生；每輪名額是全服的 1/3（無條件進位）。")
                          : std::string("## 🐉 野外首領\n全服共用一隻，先搶先贏！攻擊力越高打越快，但過程中被別人搶先擊殺就會無功而返。"))
                     + (maple_drop_event_boxes() > 0
                        ? "\n🎁 **掉落活動中**：每次擊殺改為掉落 **" + std::to_string(maple_drop_event_boxes())
                          + "** 個該首領寶箱，到 <t:" + std::to_string((int64_t)maple_drop_event.until) + ":R>"
                        : std::string())
                     + (pages > 1 ? "\n第 **" + std::to_string(page + 1) + "/" + std::to_string(pages) + "** 頁" : std::string())));
    container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
        .set_spacing(dpp::sep_small).set_divider(true));

    int start = page * MAPLE_WB_LIST_PAGE_SIZE;
    int end   = std::min(total, start + MAPLE_WB_LIST_PAGE_SIZE);
    for (int ri = start; ri < end; ri++) {
        if (rows[ri].explore_group >= 0) {
            auto& g = MAPLE_WB_EXPLORE_GROUPS[rows[ri].explore_group];
            const MapleWbRegionDef* ref = g.region_keys.empty() ? nullptr : maple_find_wb_region(g.region_keys[0]);
            int lv = ref ? ref->suggested_level : 0;
            std::string respawn_text = ref
                ? ((ref->respawn_min_lo == ref->respawn_min_hi)
                    ? std::to_string(ref->respawn_min_lo)
                    : std::to_string(ref->respawn_min_lo) + "~" + std::to_string(ref->respawn_min_hi))
                : "?";
            int hunters = 0;
            bool up = false;
            { std::lock_guard<std::mutex> lk(data_mutex);
              std::vector<std::string> keys;
              for (auto& rk : g.region_keys) keys.push_back(SK(rk));
              for (auto& [uid2, c2] : maple_data) {
                  bool in_group = std::find(keys.begin(), keys.end(), c2.wb_region) != keys.end();
                  bool exploring_group = c2.nm_explore_until > 0
                      && std::find(keys.begin(), keys.end(), c2.nm_explore_region) != keys.end();
                  if (in_group || exploring_group) hunters++;
              }
              // 這裡已經持有 data_mutex，要用 _locked 版本（maple_wb_is_up 會再鎖一次，同執行緒重複鎖會卡死/崩潰）
              for (auto& rk : keys) if (maple_wb_is_up_locked(rk, now)) { up = true; break; } }
            std::string text = "**" + g.label + "**　建議 Lv. " + std::to_string(lv)
                              + "~　（重生間隔 " + respawn_text + " 分鐘）\n" + g.desc + "\n";
            if (up) text += "😈 " + g.label + "似乎發生了奇怪的動靜...\n";
            if (hunters > 0) text += "🔍 目前 " + std::to_string(hunters) + " 人正在探索／挑戰\n";
            container.add_component_v2(dpp::component()
                .set_type(dpp::cot_section)
                .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text))
                .set_accessory(dpp::component().set_type(dpp::cot_button)
                    .set_label(up ? "🔍 探索" : "💤 都被討伐了").set_id("maple_nmexplore_" + uid_s + "_" + SK(g.key))
                    .set_style(dpp::cos_danger).set_disabled(!up)));
            continue;
        }
        auto& r = *rows[ri].region;
        std::string respawn_text = (r.respawn_min_lo == r.respawn_min_hi)
            ? std::to_string(r.respawn_min_lo)
            : std::to_string(r.respawn_min_lo) + "~" + std::to_string(r.respawn_min_hi);
        std::string text = "**" + r.name + "**　建議 Lv. " + std::to_string(r.suggested_level)
                          + "~　（重生間隔 " + respawn_text + " 分鐘）\n";
        std::string rkey = SK(r.key);
        int round_kills;
        { std::lock_guard<std::mutex> lk(data_mutex); auto sit = maple_wb_state.find(rkey);
          round_kills = sit == maple_wb_state.end() ? 0 : sit->second.round_kills; }
        text += "💀 這一輪已討伐 **" + std::to_string(round_kills) + "/" + std::to_string(maple_wb_max_winners(rkey)) + "** 隻\n";
        std::string btn_label;
        bool enterable = false;
        if (!r.open) {
            text += "🚧 尚未開放";
            btn_label = "尚未開放";
        } else if (maple_wb_is_up(rkey, now)) {
            text += "😈 " + r.name + "似乎發生了奇怪的動靜...";
            btn_label = "進入";
            enterable = true;
        } else {
            text += "⏳ 尚未重生";
            btn_label = "尚未重生";
        }
        int hunters = maple_wb_hunters_count(rkey);
        if (hunters > 0) text += "　🔍 目前 " + std::to_string(hunters) + " 人正在尋找首領";
        container.add_component_v2(dpp::component()
            .set_type(dpp::cot_section)
            .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text))
            .set_accessory(dpp::component().set_type(dpp::cot_button)
                .set_label(btn_label).set_id("maple_wbopen_" + uid_s + "_" + rkey)
                .set_style(enterable ? dpp::cos_danger : dpp::cos_secondary)
                .set_disabled(!enterable)));
    }
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    if (pages > 1)
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("◀ 上一頁").set_id(page_prefix + uid_s + "_" + std::to_string(page - 1))
            .set_style(dpp::cos_secondary).set_disabled(page <= 0));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🔄 重新整理").set_id(page_prefix + uid_s + "_" + std::to_string(page)).set_style(dpp::cos_primary));
    if (pages > 1)
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("▶ 下一頁").set_id(page_prefix + uid_s + "_" + std::to_string(page + 1))
            .set_style(dpp::cos_secondary).set_disabled(page >= pages - 1));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    // 全服／本伺服器切換
    dpp::component row2; row2.set_type(dpp::cot_action_row);
    if (gid)
        row2.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("🌐 全服首領").set_id("maple_wbrefresh_" + uid_s + "_0").set_style(dpp::cos_secondary));
    else
        row2.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("🏠 本伺服器").set_id("maple_wbsrv_" + uid_s + "_0").set_style(dpp::cos_success));
    row2.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("📖 野王圖鑑").set_id("maple_wbdex_" + uid_s + "_0").set_style(dpp::cos_secondary));
    msg.add_component_v2(row2);

    return msg;
}

static dpp::message make_maple_wb_status_msg(dpp::snowflake uid) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    const MapleWbRegionDef* region = maple_find_wb_region(c.wb_region);

    std::string content = "## ⚔️ 挑戰中 — " + (region ? region->name : c.wb_region)
                        + (maple_wb_scope_guild(c.wb_region) ? "（本伺服器）" : "") + "\n";
    if (region) content += "對手：**" + region->boss.name + "**\n";
    content += "\n你已經纏鬥了 **" + maple_fmt_duration(std::max((time_t)0, time(nullptr) - c.wb_started_at)) + "**...\n";
    content += "-# 勝負未定，用「查看戰況」確認結果。若中途被別人搶先討伐，這趟就會無功而返。";

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    std::string boss_thumb = (region ? attach_local_image(msg, region->image_url) : "");

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE7, 0x4C, 0x3C));
    container.add_component_v2(v2_section(content, boss_thumb));

    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🔍 查看戰況").set_id("maple_wbcheck_" + uid_s).set_style(dpp::cos_success));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("❌ 中斷挑戰").set_id("maple_wbcancel_" + uid_s).set_style(dpp::cos_danger));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

// 探索型隱藏王狀態畫面（夜市徒步區／克雷塞爾莊園共用）：還在1分鐘等待中就顯示倒數；時間到了就揭露抽到哪個頻道、該頻道這次有沒有邪惡的氣息
static dpp::message make_maple_nm_status_msg(dpp::snowflake uid) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    time_t now = time(nullptr);

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x8E, 0x44, 0xAD));

    const MapleWbExploreGroup* grp = maple_wb_explore_group_for_region(c.nm_explore_region);
    std::string grp_label = grp ? grp->label : "探索";

    if (now < c.nm_explore_until) {
        int remain = (int)(c.nm_explore_until - now);
        std::string waiting = grp ? grp->waiting : "正在探索...";
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("## " + grp_label + "\n" + waiting + "還要約 **" + std::to_string(remain) + "** 秒。"));
        msg.add_component_v2(container);

        dpp::component row; row.set_type(dpp::cot_action_row);
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("🔍 查看結果").set_id("maple_nmcheck_" + uid_s).set_style(dpp::cos_success));
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
        msg.add_component_v2(row);
        return msg;
    }

    const MapleWbRegionDef* region = maple_find_wb_region(c.nm_explore_region);
    bool up = region && maple_wb_is_up(c.nm_explore_region, now);
    std::string region_name = region ? region->name : c.nm_explore_region;
    if (maple_wb_scope_guild(c.nm_explore_region)) region_name += "（本伺服器）";
    std::string content = "## " + grp_label + "\n你走進了 **" + region_name + "**...\n\n";
    std::string boss_thumb;
    if (up) {
        content += "😈 空氣中瀰漫著一股邪惡的氣息...\n對手：**" + region->boss.name + "**";
        int hunters = maple_wb_hunters_count(c.nm_explore_region);
        if (hunters > 0) content += "\n🔍 目前 " + std::to_string(hunters) + " 人正在挑戰";
        boss_thumb = attach_local_image(msg, region->image_url);
    } else {
        content += "🌌 靜悄悄的，沒有感覺到什麼邪惡的氣息...";
    }
    container.add_component_v2(v2_section(content, boss_thumb));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    if (up && region) {
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("⚔️ 戰鬥").set_id("maple_wbopen_" + uid_s + "_" + c.nm_explore_region).set_style(dpp::cos_danger));
    }
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 退出").set_id("maple_nmexit_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

static dpp::message make_maple_wb_result_msg(dpp::snowflake uid, bool win, const std::string& boss_name,
                                             int64_t exp_gain, int64_t coin_gain, int level_ups,
                                             const std::vector<std::string>& drops = {}, int place = 0,
                                             int max_winners = MAPLE_WB_MAX_WINNERS, uint64_t scope_gid = 0) {
    std::string uid_s = std::to_string((uint64_t)uid);
    std::string content;
    if (win) {
        content = "## 🎉 討伐成功！\n擊敗了野外首領 **" + boss_name + "**！";
        if (place > 0) content += "（本輪第 **" + std::to_string(place) + "/" + std::to_string(max_winners) + "** 位擊殺者）";
        content += "\n\n";
        content += "✨ 獲得經驗值 +**" + std::to_string(exp_gain) + "**\n";
        content += "🪙 獲得瘋幣 +**" + std::to_string(coin_gain) + "**\n";
        for (auto& d : drops) content += "🎁 " + d + "\n";
        if (level_ups > 0) content += "\n🆙 **升級！** 連升 **" + std::to_string(level_ups) + "** 級！";
    } else {
        content = "## 💨 無功而返\n晚了一步，**" + boss_name + "** 這一輪的名額已經被別人搶完了...下次動作要快！";
    }
    if (scope_gid) content += "\n-# 🏠 本伺服器首領";

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(win ? 0x2E : 0x95, win ? 0xCC : 0x95, win ? 0x71 : 0x95));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(content));

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label(scope_gid ? "🐉 本伺服器首領" : "🐉 野外首領")
        .set_id(scope_gid ? "maple_wbsrv_" + uid_s + "_0" : "maple_wb_" + uid_s).set_style(dpp::cos_primary));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🏠 大廳").set_id("lobby_main_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

static dpp::message make_maple_wb_msg(dpp::snowflake uid) {
    MapleCharacter c = maple_get_or_create(uid);
    if (maple_is_wb_fighting(c)) return make_maple_wb_status_msg(uid);
    if (c.nm_explore_until > 0) return make_maple_nm_status_msg(uid);
    return make_maple_wb_region_list_msg(uid);
}

// ─── 突襲首領：畫面 ───────────────────────────────────────────────────────────
static dpp::message make_maple_raid_lobby_msg(dpp::snowflake uid, const std::string& room_id);
static dpp::message make_maple_raid_status_msg(dpp::snowflake uid, const std::string& room_id);

static dpp::message make_maple_raid_boss_list_msg(dpp::snowflake uid) {
    std::string uid_s = std::to_string((uint64_t)uid);
    MapleCharacter c = maple_get_or_create(uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xC0, 0x39, 0x2B));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## 💥 突襲首領\n選擇首領後開房間、或加入別人開的房間，最多 " +
                     std::to_string(MAPLE_RAID_ROOM_MAX_MEMBERS) + " 人。開始討伐後會自動計算進度，"
                     "每討伐 " + std::to_string(MAPLE_RAID_CHECKIN_INTERVAL_SEC / 60) + " 分鐘需要任一人簽到才會繼續累計。\n"
                     "📅 本週已挑戰：**" + std::to_string(maple_raid_week_used(c)) + " / " + std::to_string(maple_raid_week_allowed(c))
                     + "** 次（可到商店的特殊商店花瘋幣買額外次數，一週最多買 "
                     + std::to_string(MAPLE_RAID_EXTRA_ATTEMPT_MAX_BUYS) + " 次，前2次每次10000、後2次每次50000）"));
    container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
        .set_spacing(dpp::sep_small).set_divider(true));

    for (auto& b : MAPLE_RAID_BOSSES) {
        // 還沒開放的首領：有排定開放時間的（例如殘暴炎魔）照常顯示並標註開放時間，沒有排程的直接不顯示
        if (!maple_raid_boss_open(b) && maple_raid_boss_open_at(b) == 0) continue;
        int open_rooms = 0;
        { std::lock_guard<std::mutex> lk(data_mutex);
          for (auto& [id, r] : maple_raid_rooms) if (r.boss_key == b.key) open_rooms++; }
        std::string text = "**" + b.name + "**　建議 Lv. " + std::to_string(b.suggested_level) + "~\n"
                          + (b.hide_hp ? std::string("？？？（血量未知）") : ("HP " + std::to_string(b.hp)))
                          + "　目前 " + std::to_string(open_rooms) + " 間房間進行中";
        if (b.checkin_count >= 2)
            text += "\n-# 📢 每 " + std::to_string(MAPLE_RAID_CHECKIN_INTERVAL_SEC / 60) + " 分鐘隨機點名 "
                  + std::to_string(b.checkin_count) + " 人簽到，被點到的人都簽到才會繼續";
        else if (b.checkin_random)
            text += "\n-# 📢 每 " + std::to_string(MAPLE_RAID_CHECKIN_INTERVAL_SEC / 60) + " 分鐘隨機點名 1 人簽到才會繼續";
        if (b.full_checkin12)
            text += "\n-# 📢 每 " + std::to_string(MAPLE_RAID_FULLCHECKIN_INTERVAL_SEC / 60) + " 分鐘全員都要簽到才會繼續";
        if (b.roulette_duel)
            text += "\n-# 🔫 每 " + std::to_string(MAPLE_RAID_ROULETTE_INTERVAL_SEC / 60) + " 分鐘隨機1人跟炎魔玩俄羅斯輪盤："
                  + "贏了立刻對炎魔造成" + std::to_string(MAPLE_RAID_ROULETTE_HIT_PCT) + "%傷害，全隊" + std::to_string(MAPLE_RAID_ROULETTE_BUFF_SEC / 60)
                  + "分鐘傷害×2、贏家本人×5；中彈的人" + std::to_string(MAPLE_RAID_ROULETTE_DEBUFF_SEC / 60)
                  + "分鐘無法輸出，第一人中彈可以呼叫另一位隊友重試";
        if (maple_raid_boss_has_trio(b.key))
            text += "\n-# 👥 可開三人模式：最多 " + std::to_string(MAPLE_RAID_TRIO_MAX_MEMBERS)
                  + " 人（可帶假人，假人佔1格），HP 減半（" + std::to_string(b.hp / 2) + "），輪盤只有一輪，輸了不換人，輸的人自己"
                  + std::to_string(MAPLE_RAID_ROULETTE_DEBUFF_SEC / 60) + "分鐘無法輸出";
        if (b.guess_game)
            text += "\n-# 🎯 每 " + std::to_string(MAPLE_RAID_GUESS_INTERVAL_SEC / 60) + " 分鐘指定 1 人猜數字（幾A幾B，最多 "
                  + std::to_string(MAPLE_RAID_GUESS_MAX_TRIES) + " 次），越快猜中增傷越高；10 次沒猜中＝突襲失敗（不扣次數）";
        if (b.min_level > 0) text += "\n-# 🔒 入場需要等級 " + std::to_string(b.min_level) + " 以上";
        const bool b_open = maple_raid_boss_open(b);
        std::string open_label = "尚未開放";
        if (!b_open) {
            time_t at = maple_raid_boss_open_at(b);
            if (at > 0) {
                time_t local = at + 8 * 3600; // 顯示用 UTC+8
                std::tm tmv{}; gmtime_s(&tmv, &local);
                char buf[32]; std::strftime(buf, sizeof(buf), "%m/%d %H:%M", &tmv);
                open_label = std::string(buf) + " 開啟";
                text += "\n-# 🚧 尚未開放，**" + open_label + "**";
            } else {
                text += "\n-# 🚧尚未開放";
            }
        }
        container.add_component_v2(dpp::component()
            .set_type(dpp::cot_section)
            .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text))
            .set_accessory(dpp::component().set_type(dpp::cot_button)
                .set_label(b_open ? "查看房間" : open_label)
                .set_id("maple_raidsel_" + uid_s + "_" + b.key)
                .set_style(b_open ? dpp::cos_success : dpp::cos_secondary)
                .set_disabled(!b_open)));
    }
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

static dpp::message make_maple_raid_room_list_msg(dpp::snowflake uid, const std::string& boss_key) {
    std::string uid_s = std::to_string((uint64_t)uid);
    const MapleRaidBossDef* boss = maple_find_raid_boss(boss_key);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xC0, 0x39, 0x2B));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## 💥 " + (boss ? boss->name : boss_key) + " — 房間列表"));
    container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
        .set_spacing(dpp::sep_small).set_divider(true));

    bool any = false;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [id, r] : maple_raid_rooms) {
            if (r.boss_key != boss_key || r.state != "waiting") continue;
            any = true;
            std::string leader_name;
            for (auto& m : r.members) if (m.uid == r.leader_uid) leader_name = m.display_name;
            int cap = maple_raid_room_cap(r) - (r.has_companion ? 1 : 0);
            std::string text = "👑 " + (leader_name.empty() ? "隊長" : leader_name) + " 的房間　"
                              + (r.trio_mode ? "👥三人模式　" : "")
                              + std::to_string(r.members.size()) + "/" + std::to_string(cap) + " 人"
                              + (r.has_companion ? "　🤖帶了假人" : "");
            bool full = (int)r.members.size() >= cap;
            container.add_component_v2(dpp::component()
                .set_type(dpp::cot_section)
                .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text))
                .set_accessory(dpp::component().set_type(dpp::cot_button)
                    .set_label(full ? "已滿" : "加入").set_id("maple_raidjoin_" + uid_s + "_" + id)
                    .set_style(dpp::cos_success).set_disabled(full)));
        }
    }
    if (!any) {
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("目前沒有招募中的房間，開一間新的吧。"));
    }
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🆕 開啟新房間").set_id("maple_raidcreate_" + uid_s + "_" + boss_key).set_style(dpp::cos_primary));
    if (maple_raid_boss_has_trio(boss_key))
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("👥 開三人房").set_id("maple_raidcreate3_" + uid_s + "_" + boss_key).set_style(dpp::cos_primary));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_ambush_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

static dpp::message make_maple_raid_lobby_msg(dpp::snowflake uid, const std::string& room_id) {
    std::string uid_s = std::to_string((uint64_t)uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    std::string content;
    bool exists = false, is_leader = false, is_member = false;
    std::string boss_name; int64_t boss_hp = 0; bool hide_hp = false; std::string boss_image_path;
    std::vector<std::string> member_lines;
    bool has_companion = false, can_toggle_companion_on = false;
    int room_cap = MAPLE_RAID_ROOM_MAX_MEMBERS; bool trio = false;
    std::string companion_buff_name;
    bool show_claim_toggle = false, my_claim = true, my_has_attempt = false;
    std::string attempt_text;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        MapleRaidRoom* room = maple_find_raid_room(room_id);
        if (room) {
            exists = true;
            is_leader = maple_raid_room_is_leader(*room, uid);
            is_member = maple_raid_room_has_member(*room, uid);
            const MapleRaidBossDef* boss = maple_find_raid_boss(room->boss_key);
            boss_name = boss ? boss->name : room->boss_key;
            boss_hp = maple_raid_room_hp(*room, boss);
            hide_hp = boss && boss->hide_hp;
            if (boss) boss_image_path = boss->image_url;
            for (auto& m : room->members) {
                member_lines.push_back((m.uid == room->leader_uid ? "👑 " : "• ") + m.display_name
                                       + (m.claim ? "" : "（只幫打，不領獎）"));
                if (m.uid == uid && maple_raid_unlimited(uid)) {
                    show_claim_toggle = true;
                    my_claim = m.claim;
                    auto cit = maple_data.find(uid);
                    if (cit != maple_data.end()) {
                        my_has_attempt = maple_raid_week_has_attempt(cit->second);
                        attempt_text = std::to_string(maple_raid_week_used(cit->second)) + " / "
                                     + std::to_string(maple_raid_week_allowed(cit->second));
                    }
                }
            }
            has_companion = room->has_companion;
            auto lit = maple_data.find(room->leader_uid);
            const MapleCompanionBuffDef* lb = (lit != maple_data.end()) ? maple_companion_active(lit->second) : nullptr;
            if (lb) companion_buff_name = lb->name;
            can_toggle_companion_on = lb && (int)room->members.size() < maple_raid_room_cap(*room);
            room_cap = maple_raid_room_cap(*room);
            trio = room->trio_mode;
            if (has_companion) member_lines.push_back("🤖 假人夥伴" + (companion_buff_name.empty() ? "" : ("（提供 " + companion_buff_name + "）")));
        }
    }
    if (!exists) {
        content = "## ❌ 房間不存在\n這間房間已經解散或已經開始討伐了。";
    } else {
        content = "## 💥 " + boss_name + "（招募中）" + (trio ? "👥三人模式" : "") + "\n"
                 + (hide_hp ? "血量未知" : ("HP " + std::to_string(boss_hp)))
                 + (trio ? "\n-# 三人模式：輪盤只有一輪，輸了不換人重試" : "")
                 + "\n\n**隊員 " + std::to_string(member_lines.size()) + "/" + std::to_string(room_cap) + "**\n";
        for (auto& l : member_lines) content += l + "\n";
        if (show_claim_toggle)
            content += "\n🎁 這場結算：" + std::string(my_claim ? "**消耗 1 次領獎次數領獎**" : "**只幫打，不領獎**")
                     + "（本週已用 " + attempt_text + "）";
    }

    std::string boss_thumb = attach_local_image(msg, boss_image_path);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xC0, 0x39, 0x2B));
    container.add_component_v2(v2_section(content, boss_thumb));
    msg.add_component_v2(container);

    if (exists && show_claim_toggle) {
        dpp::component crow; crow.set_type(dpp::cot_action_row);
        crow.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label(my_claim ? "🙅 改成只幫打" : (my_has_attempt ? "🎁 改成領獎" : "🎁 改成領獎（次數已用完）"))
            .set_id("maple_raidclaim_" + uid_s + "_" + room_id)
            .set_style(my_claim ? dpp::cos_secondary : dpp::cos_success)
            .set_disabled(!my_claim && !my_has_attempt));
        msg.add_component_v2(crow);
    }

    if (exists) {
        dpp::component row; row.set_type(dpp::cot_action_row);
        if (is_leader) {
            row.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("▶️ 開始討伐").set_id("maple_raidstart_" + uid_s + "_" + room_id).set_style(dpp::cos_success));
            row.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("🚪 踢除隊員").set_id("maple_raidkickopen_" + uid_s + "_" + room_id).set_style(dpp::cos_secondary));
            row.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("❌ 解散房間").set_id("maple_raiddisband_" + uid_s + "_" + room_id).set_style(dpp::cos_danger));
            row.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label(has_companion ? "👻 卸下假人" : "👻 帶上假人")
                .set_id("maple_raidcompanion_" + uid_s + "_" + room_id)
                .set_style(dpp::cos_secondary)
                .set_disabled(!has_companion && !can_toggle_companion_on));
        } else if (is_member) {
            row.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("🚪 離開房間").set_id("maple_raidleave_" + uid_s + "_" + room_id).set_style(dpp::cos_danger));
        }
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("🔄 刷新").set_id("maple_raidlobby_" + uid_s + "_" + room_id).set_style(dpp::cos_secondary));
        msg.add_component_v2(row);
    }

    dpp::component row2; row2.set_type(dpp::cot_action_row);
    row2.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_ambush_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row2);
    return msg;
}

static dpp::message make_maple_raid_kick_pick_msg(dpp::snowflake uid, const std::string& room_id) {
    std::string uid_s = std::to_string((uint64_t)uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xC0, 0x39, 0x2B));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content("## 🚪 踢除隊員"));

    bool any = false;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        MapleRaidRoom* room = maple_find_raid_room(room_id);
        if (room) {
            for (auto& m : room->members) {
                if (m.uid == room->leader_uid) continue;
                any = true;
                container.add_component_v2(dpp::component()
                    .set_type(dpp::cot_section)
                    .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(m.display_name))
                    .set_accessory(dpp::component().set_type(dpp::cot_button)
                        .set_label("踢除").set_id("maple_raidkickdo_" + uid_s + "_" + room_id + "_" + std::to_string((uint64_t)m.uid))
                        .set_style(dpp::cos_danger)));
            }
        }
    }
    if (!any) container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content("沒有其他隊員可以踢。"));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_raidlobby_" + uid_s + "_" + room_id).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

static dpp::message make_maple_raid_status_msg(dpp::snowflake uid, const std::string& room_id) {
    std::string uid_s = std::to_string((uint64_t)uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    std::string content;
    bool exists = false, is_leader = false, paused = false, defeated = false, is_designee = false;
    bool show_checkin = false, is_guesser = false, is_dueler = false, is_rd_caller = false;
    std::string boss_image_path;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        MapleRaidRoom* room = maple_find_raid_room(room_id);
        if (room) {
            exists = true;
            is_leader = maple_raid_room_is_leader(*room, uid);
            const MapleRaidBossDef* boss = maple_find_raid_boss(room->boss_key);
            int64_t hp = maple_raid_room_hp(*room, boss);
            time_t now = time(nullptr);
            int64_t dealt = maple_raid_damage_dealt_locked(*room, now);
            if (dealt >= hp && hp > 0) { dealt = hp; defeated = true; room->state = "won"; }
            paused = (room->resume_at <= 0) && !defeated;
            int pct = hp > 0 ? (int)(dealt * 100 / hp) : 0;
            int64_t secs_now = maple_raid_progress_secs_locked(*room, now); // 有效討伐秒數：簽到/點名/輪盤等機制都是照這個時鐘的倍數觸發
            bool pool_mode = boss && (boss->checkin_count >= 2 || (boss->checkin_count == 1 && boss->checkin_random));
            is_designee = paused && maple_raid_can_checkin(*room, boss, uid);
            is_guesser  = paused && room->guess_active && room->guess_uid == uid;
            is_dueler   = paused && room->rd_active && room->rd_uid == uid && room->rd_call_uid == 0;
            is_rd_caller = room->rd_active && room->rd_call_uid != 0 && maple_raid_room_has_member(*room, uid);
            // 簽到、猜數字、輪盤可能同時觸發：每一種都各自顯示按鈕，誰先做都可以
            show_checkin = paused && (!room->checkin_pending.empty() || !room->fullcheckin_pending.empty()
                                      || (!pool_mode && !room->guess_active && !room->rd_active));

            bool hide_hp = boss && boss->hide_hp;
            if (boss) boss_image_path = boss->image_url;
            content = "## ⚔️ 討伐中 — " + (boss ? boss->name : room->boss_key) + "\n"
                     + (hide_hp ? std::string("血量未知，持續攻擊中…") : ("血量：" + std::to_string(dealt) + " / " + std::to_string(hp) + "（" + std::to_string(pct) + "%）"))
                     + "\n隊員：" + std::to_string(room->members.size() + (room->has_companion ? 1 : 0)) + " 人"
                     + "\n⏱️ 已討伐 " + std::to_string(secs_now / 60) + " 分 " + std::to_string(secs_now % 60) + " 秒（有效時間，暫停不計）\n";
            // 每位隊員目前的 DPS、提供的團隊增益與增益帶來的額外隊伍 DPS（依目前裝備／技能即時計算）
            auto fmt_dps = [](double v) { char b[32]; snprintf(b, sizeof(b), "%.1f", v); return std::string(b); };
            for (auto& m : room->members) {
                auto mit = maple_data.find(m.uid);
                if (mit == maple_data.end()) continue;
                bool disabled = std::find(room->dmg_disabled_uids.begin(), room->dmg_disabled_uids.end(), m.uid)
                                != room->dmg_disabled_uids.end();
                std::string line = "-# " + (m.display_name.empty() ? "<@" + std::to_string((uint64_t)m.uid) + ">" : m.display_name)
                                 + "　⚔️ " + fmt_dps(maple_raid_member_dps_locked(mit->second, *room)) + " DPS"
                                 + (disabled ? "（🚫 目前無法輸出）" : "");
                content += line + "\n";
            }
            if (room->has_companion) {
                auto lit = maple_data.find(room->leader_uid);
                const MapleCompanionBuffDef* lb = (lit != maple_data.end()) ? maple_companion_active(lit->second) : nullptr;
                std::string buff_txt;
                if (lb) {
                    buff_txt = "";
                }
                content += "-# 🤖 假人夥伴　⚔️ " + fmt_dps(maple_raid_companion_dps_locked(*room)) + " DPS" + buff_txt + "\n";
            }
            if (room->shield_buff_active && !defeated)
                content += "🛡️ 聖盾護鎧：跳過簽到中，全隊首領傷害 +10%（到下次真正簽到完成為止）\n";
            if (boss && boss->guess_game && !defeated) {
                content += "🔥 目前傷害倍率：**" + maple_raid_mult_text(room->dmg_mult_x10) + "**";
                if (!room->guess_active) {
                    int64_t left = std::max<int64_t>(0, room->next_guess_secs - secs_now);
                    content += "　（下次猜數字：再討伐 " + std::to_string((left + 59) / 60) + " 分鐘）";
                }
                content += "\n";
            }
            if (boss && boss->roulette_duel && !defeated) {
                if (room->dmg_mult_until_secs > secs_now)
                    content += "🔥 全隊傷害 ×2" + (room->dmg_winner_uid != 0 ? "、<@" + std::to_string((uint64_t)room->dmg_winner_uid) + "> 本人 ×5" : std::string())
                             + " 剩餘約 " + std::to_string((room->dmg_mult_until_secs - secs_now + 59) / 60) + " 分鐘\n";
                if (room->dmg_disabled_until_secs > secs_now && !room->dmg_disabled_uids.empty()) {
                    content += "🚫 無法輸出：";
                    for (auto p : room->dmg_disabled_uids) content += "<@" + std::to_string((uint64_t)p) + "> ";
                    content += "（剩餘約 " + std::to_string((room->dmg_disabled_until_secs - secs_now + 59) / 60) + " 分鐘）\n";
                }
            }
            if (defeated) content += "\n💀 **首領已被擊敗！**" + std::string(is_leader ? "　按下方「結算」發放獎勵。" : "　等隊長按「結算」。");
            else if (paused) {
                if (room->guess_active) {
                    content += "\n🎯 **猜數字中，計時暫停**：<@" + std::to_string((uint64_t)room->guess_uid)
                             + "> 請猜 4 個不重複的數字（已猜 " + std::to_string(room->guess_history.size()) + " / "
                             + std::to_string(MAPLE_RAID_GUESS_MAX_TRIES) + " 次）\n-# 🅰️ = 數字對且位置對　🅱️ = 數字對但位置錯";
                    for (auto& [g, res] : room->guess_history) content += "\n`" + g + "`　→　**" + res + "**";
                }
                if (!room->checkin_pending.empty()) {
                    content += "\n⏸️ **點名簽到**：";
                    for (auto p : room->checkin_pending) content += "<@" + std::to_string((uint64_t)p) + "> ";
                    content += "\n-# 被點到的人都簽到才會繼續累計進度";
                } else if (!pool_mode && !room->guess_active) {
                    content += "\n⏸️ **已暫停，輪到 <@" + std::to_string((uint64_t)maple_raid_checkin_designee(*room)) + "> 簽到才會繼續累計進度**";
                }
                if (!room->fullcheckin_pending.empty()) {
                    content += "\n⏸️ **全員點名**：";
                    for (auto p : room->fullcheckin_pending) content += "<@" + std::to_string((uint64_t)p) + "> ";
                    content += "\n-# 全部的人都簽到才會繼續累計進度";
                }
                if (room->rd_active && room->rd_call_uid != 0) {
                    content += "\n💀 **炎魔贏了！**<@" + std::to_string((uint64_t)room->rd_uid) + "> 中彈，等待呼叫 <@"
                             + std::to_string((uint64_t)room->rd_call_uid) + "> 幫忙（到輪盤頁按按鈕），結束前暫停累計進度";
                } else if (room->rd_active) {
                    content += "\n🔫 **俄羅斯輪盤對決中**：<@" + std::to_string((uint64_t)room->rd_uid) + ">"
                             + (room->rd_is_retry ? "（重試）" : "") + " 正在跟炎魔對決（第 "
                             + std::to_string(room->rd_current_chamber) + " / 6 發），結束前暫停累計進度";
                }
            }
            else content += "\n▶️ 自動討伐中…";
            if (!defeated && !room->guess_active && !room->guess_note.empty()) content += "\n-# " + room->guess_note;
            if (!defeated && !room->roulette_note.empty()) content += "\n-# " + room->roulette_note;
        }
    }
    if (!exists) content = "## ❌ 找不到這場討伐\n可能已經結算過了。";

    std::string boss_thumb = attach_local_image(msg, boss_image_path);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(defeated ? dpp::utility::rgb(0xF1, 0xC4, 0x0F) : dpp::utility::rgb(0xC0, 0x39, 0x2B));
    container.add_component_v2(v2_section(content, boss_thumb));
    msg.add_component_v2(container);

    if (exists) {
        dpp::component row; row.set_type(dpp::cot_action_row);
        if (defeated) {
            if (is_leader)
                row.add_component(dpp::component().set_type(dpp::cot_button)
                    .set_label("🏆 結算").set_id("maple_raidsettle_" + uid_s + "_" + room_id).set_style(dpp::cos_success));
        } else if (paused) {
            if (show_checkin)
                row.add_component(dpp::component().set_type(dpp::cot_button)
                    .set_label(is_designee ? "✅ 簽到，繼續討伐" : "⏳ 還沒輪到你簽到")
                    .set_id("maple_raidcheckin_" + uid_s + "_" + room_id)
                    .set_style(is_designee ? dpp::cos_success : dpp::cos_secondary)
                    .set_disabled(!is_designee));
            if (is_guesser)
                row.add_component(dpp::component().set_type(dpp::cot_button)
                    .set_label("🎯 猜數字").set_id("maple_raidguess_" + uid_s + "_" + room_id)
                    .set_style(dpp::cos_primary));
            if (is_dueler || (paused && is_rd_caller))
                row.add_component(dpp::component().set_type(dpp::cot_button)
                    .set_label(is_dueler ? "🔫 進入對決" : "📣 輪盤：呼叫隊友").set_id("maple_raidroulette_" + uid_s + "_" + room_id)
                    .set_style(dpp::cos_primary));
        }
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("✨ buff詳情").set_id("maple_raidbuff_" + uid_s + "_" + room_id).set_style(dpp::cos_secondary));
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("🔄 刷新").set_id("maple_raidstatus_" + uid_s + "_" + room_id).set_style(dpp::cos_secondary));
        if (!defeated && is_leader)
            row.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("放棄討伐").set_id("maple_raidquit_" + uid_s + "_" + room_id)
                .set_style(dpp::cos_danger).set_emoji("🏳️", 0));
        msg.add_component_v2(row);
    }

    dpp::component row2; row2.set_type(dpp::cot_action_row);
    row2.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回大廳").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row2);
    return msg;
}

// buff詳情：每位隊員的每個團隊增益技能，各替「每個受益者」多加了多少 DPS（暫時歸零該技能重算的差值）
static dpp::message make_maple_raid_buff_detail_msg(const std::string& room_id) {
    std::string txt = "## ✨ buff詳情\n";
    auto fmt = [](double v) { char b[32]; snprintf(b, sizeof(b), "%.1f", v); return std::string(b); };
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        MapleRaidRoom* room = maple_find_raid_room(room_id);
        if (!room) txt = "❌ 找不到這場討伐！";
        else {
            std::vector<std::string> names; // 受益者：每位隊員，最後是假人夥伴
            for (auto& m : room->members)
                names.push_back(m.display_name.empty() ? "<@" + std::to_string((uint64_t)m.uid) + ">" : m.display_name);
            if (room->has_companion) names.push_back("🤖 假人夥伴");
            auto dps_vec = [&]() {
                std::vector<double> v;
                for (auto& m : room->members) {
                    auto it = maple_data.find(m.uid);
                    v.push_back(it != maple_data.end() ? maple_raid_member_dps_locked(it->second, *room) : 0.0);
                }
                if (room->has_companion) v.push_back(maple_raid_companion_dps_locked(*room));
                return v;
            };
            auto diff_line = [&](const std::vector<double>& a, const std::vector<double>& b) {
                std::string out; bool has = false;
                for (size_t k = 0; k < a.size() && k < names.size(); k++) {
                    double d = a[k] - b[k];
                    if (d < 0.05) continue;
                    out += (has ? "、" : "") + names[k] + " +" + fmt(d);
                    has = true;
                }
                return has ? out : std::string();
            };
            txt += "全隊 DPS：**" + fmt(maple_raid_team_total_dps_locked(*room)) + "**\n";
            bool any = false;
            for (auto& m : room->members) {
                auto mit = maple_data.find(m.uid);
                if (mit == maple_data.end()) continue;
                std::string block;
                for (auto& b : MAPLE_RAID_TEAM_BUFFS) {
                    auto sit = mit->second.skill_levels.find(b.key);
                    if (sit == mit->second.skill_levels.end() || sit->second <= 0) continue;
                    int saved = sit->second;
                    std::vector<double> full = dps_vec();
                    sit->second = 0;
                    std::vector<double> without = dps_vec();
                    sit->second = saved;
                    std::string line = diff_line(full, without);
                    bool dup = false;
                    if (line.empty()) { // 重複：把其他隊員同名增益暫時歸零，算「只有他有」的加成
                        std::vector<std::pair<int*, int>> restore;
                        for (auto& m2 : room->members) {
                            if (m2.uid == m.uid) continue;
                            auto m2it = maple_data.find(m2.uid);
                            if (m2it == maple_data.end()) continue;
                            for (auto& b2 : MAPLE_RAID_TEAM_BUFFS) {
                                if (std::string(b2.name) != b.name) continue;
                                auto s2 = m2it->second.skill_levels.find(b2.key);
                                if (s2 != m2it->second.skill_levels.end() && s2->second > 0) {
                                    restore.push_back({&s2->second, s2->second});
                                    s2->second = 0;
                                }
                            }
                        }
                        std::vector<double> aw = dps_vec();
                        sit->second = 0;
                        std::vector<double> awo = dps_vec();
                        sit->second = saved;
                        for (auto& [ptr, v] : restore) *ptr = v;
                        line = diff_line(aw, awo);
                        dup = true;
                    }
                    if (line.empty()) line = "沒有加成";
                    block += "・" + std::string(b.name) + "　" + line + (dup ? "　⚠️ 與隊友重複" : "") + "\n";
                }
                if (block.empty()) continue;
                any = true;
                txt += "\n**" + names[&m - &room->members[0]] + "**\n" + block;
            }
            if (room->has_companion) {
                auto lit = maple_data.find(room->leader_uid);
                const MapleCompanionBuffDef* lb = (lit != maple_data.end()) ? maple_companion_active(lit->second) : nullptr;
                if (lb) {
                    any = true;
                    std::vector<double> full = dps_vec();
                    g_raid_companion_buff_off = true;
                    std::vector<double> without = dps_vec();
                    g_raid_companion_buff_off = false;
                    std::string line = diff_line(full, without);
                    if (line.empty()) line = "突襲不生效或與隊友重複";
                    txt += "\n**🤖 假人夥伴**\n・" + lb->name + "　" + line + "\n";
                }
            }
            if (!any) txt += "\n目前隊伍裡沒有人有團隊增益技能。";
            else txt += "\n-# 數字＝把該技能歸零後，那個人的 DPS 少掉的量；重複＝隊友有一樣高的同技能，改算「假設只有他有」的加成。";
        }
    }
    if (txt.size() > 1900) txt = txt.substr(0, 1900) + "…";
    dpp::message m(txt);
    m.set_flags(dpp::m_ephemeral);
    return m;
}

// 放棄討伐的確認視窗：只有隊長會看到「放棄討伐」按鈕，按下後跳這個視窗二次確認
static dpp::message make_maple_raid_quit_confirm_msg(dpp::snowflake uid, const std::string& room_id) {
    std::string uid_s = std::to_string((uint64_t)uid);
    dpp::message m("⚠️ 確定要放棄這場討伐嗎？目前累計的進度會全部消失，房間直接解散，沒有任何獎勵。");
    m.set_flags(dpp::m_ephemeral);
    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("✅ 確認放棄").set_id("maple_raidquitok_" + uid_s + "_" + room_id)
        .set_style(dpp::cos_danger));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("❌ 取消").set_id("maple_raidquitcancel_" + uid_s + "_" + room_id)
        .set_style(dpp::cos_secondary));
    m.add_component(row);
    return m;
}

// 俄羅斯輪盤對決畫面：只有 room.rd_uid 本人能操作，其他人看到的是只讀訊息（引導回戰況頁看進度）
static dpp::message make_maple_raid_roulette_msg(dpp::snowflake uid, const std::string& room_id) {
    std::string uid_s = std::to_string((uint64_t)uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    std::string content;
    bool active = false, my_turn = false, can_pass = false, can_cheat = false, cheat_used = false;
    bool calling = false, can_call = false;
    std::string call_name;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        MapleRaidRoom* room = maple_find_raid_room(room_id);
        auto add_log = [&](MapleRaidRoom* r) {
            if (!r->rd_log.empty()) {
                content += "\n\n**過程記錄：**";
                for (auto& line : r->rd_log) content += "\n" + line;
            }
        };
        if (room && room->rd_active && room->rd_call_uid != 0) {
            calling = true;
            for (auto& m : room->members) {
                if (m.uid == uid) can_call = true;
                if (m.uid == room->rd_call_uid) call_name = m.display_name;
            }
            if (call_name.empty()) call_name = "隊友";
            content = "## 💀 炎魔贏了！\n<@" + std::to_string((uint64_t)room->rd_uid) + "> 中彈倒下，接下來 "
                    + std::to_string(MAPLE_RAID_ROULETTE_DEBUFF_SEC / 60) + " 分鐘無法輸出。\n"
                    + "下一位被點到的是 <@" + std::to_string((uint64_t)room->rd_call_uid) + ">，按下方按鈕呼叫他來幫忙重試！";
            add_log(room);
        } else if (room && room->rd_active) {
            active = true;
            my_turn = room->rd_player_turn && room->rd_uid == uid;
            can_pass = my_turn && room->rd_shots_this_turn >= 1;
            can_cheat = my_turn && maple_raid_rd_can_cheat(*room);
            cheat_used = room->rd_cheat_used;
            content = "## 🔫 俄羅斯輪盤對決" + std::string(room->rd_is_retry ? "（重試）" : "") + "\n"
                    + "對手：殘暴炎魔　目前第 **" + std::to_string(room->rd_current_chamber) + " / 6** 發\n";
            if (room->rd_uid == uid)
                content += room->rd_player_turn ? std::string("輪到你了！至少要開一槍，安全的話可以選擇繼續開或過。")
                                                   + (room->rd_cheat_used ? "" : "\n-# 🃏 每場對決可以「作弊！」一次：你忽然對炎魔射了一槍！（這槍換炎魔吃）用完可以正常過")
                                                 : "炎魔剛結算完，正在換手…（刷新看最新狀況）";
            else
                content += "輪到 <@" + std::to_string((uint64_t)room->rd_uid) + "> 對決，其他人只能旁觀。";
            add_log(room);
        } else if (room && !room->roulette_note.empty()) {
            content = "## 🔫 俄羅斯輪盤對決已結束\n" + room->roulette_note;
            add_log(room);
        } else {
            content = "## ❌ 目前沒有進行中的對決\n可能已經結束了，回戰況頁看最新進度。";
        }
    }

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xC0, 0x39, 0x2B));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(content));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    if (calling) {
        std::string label = "📣 呼叫 " + call_name + " 幫忙！";
        if (label.size() > 78) label = "📣 呼叫隊友幫忙！";
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label(label).set_id("maple_raidrlcall_" + uid_s + "_" + room_id)
            .set_style(dpp::cos_danger).set_disabled(!can_call));
    }
    if (active) {
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("🔫 開槍").set_id("maple_raidrlfire_" + uid_s + "_" + room_id)
            .set_style(dpp::cos_danger).set_disabled(!my_turn));
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("⏭️ 過").set_id("maple_raidrlpass_" + uid_s + "_" + room_id)
            .set_style(dpp::cos_secondary).set_disabled(!can_pass));
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label(cheat_used ? "🃏 已作弊" : "🃏 作弊！").set_id("maple_raidrlcheat_" + uid_s + "_" + room_id)
            .set_style(dpp::cos_primary).set_disabled(!can_cheat));
    }
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🔄 刷新").set_id("maple_raidroulette_" + uid_s + "_" + room_id).set_style(dpp::cos_secondary));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回戰況").set_id("maple_raidstatus_" + uid_s + "_" + room_id).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

// 突襲首領入口：依角色目前是否在房間裡，導去房間大廳／討伐狀態／首領列表
static dpp::message make_maple_ambush_msg(dpp::snowflake uid) {
    std::string room_id;
    std::string room_state;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        MapleCharacter& c = maple_data[uid];
        if (!c.raid_room_id.empty()) {
            MapleRaidRoom* room = maple_find_raid_room(c.raid_room_id);
            if (room) { room_id = room->id; room_state = room->state; }
            else c.raid_room_id.clear(); // 房間已經不存在了（可能被結算清掉），清掉殘留參照
        }
    }
    if (!room_id.empty())
        return room_state == "waiting" ? make_maple_raid_lobby_msg(uid, room_id) : make_maple_raid_status_msg(uid, room_id);
    return make_maple_raid_boss_list_msg(uid);
}

// ─── 陣營系統：畫面 ───────────────────────────────────────────────────────────

static dpp::message make_maple_faction_msg(dpp::snowflake uid) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x27, 0xAE, 0x60));
    std::string content = "## 🏳️ 陣營系統\n";
    if (c.faction_key.empty()) {
        content += "你還沒有加入任何陣營。加入需要繳交 **" + std::to_string(MAPLE_FACTION_JOIN_FEE) + "** 瘋幣入會費。";
    } else {
        const MapleFactionDef* f = maple_find_faction(c.faction_key);
        MapleFactionState st; int members = 0;
        { std::lock_guard<std::mutex> lk(data_mutex);
          st = maple_faction_state_of(c.faction_key);
          members = maple_faction_member_count_locked(c.faction_key); }
        int64_t need = maple_faction_exp_to_next(st.level);
        bool fmax = st.level >= MAPLE_FACTION_MAX_LEVEL;
        content += "目前陣營：**" + (f ? f->name : c.faction_key) + "**\n"
                 + "陣營等級：Lv. " + std::to_string(st.level)
                 + (fmax ? std::string("　（已達上限 Lv. ") + std::to_string(MAPLE_FACTION_MAX_LEVEL) + "）\n"
                         : "　" + hp_bar((int)std::min<int64_t>(st.exp, need), (int)need, 10)
                           + "　" + std::to_string(st.exp) + "/" + std::to_string(need) + " EXP\n")
                 + "陣營人數：**" + std::to_string(members) + "** 人";
    }
    content += "\n🪙 瘋幣：**" + std::to_string(c.coins) + "**";
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(content));
    msg.add_component_v2(container);

    if (c.faction_key.empty()) {
        dpp::component row; row.set_type(dpp::cot_action_row);
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("➕ 加入陣營").set_id("maple_factionpick_" + uid_s).set_style(dpp::cos_success));
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
        msg.add_component_v2(row);
    } else {
        dpp::component row1; row1.set_type(dpp::cot_action_row);
        row1.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("👥 成員").set_id("maple_factionmembers_" + uid_s + "_0").set_style(dpp::cos_secondary));
        row1.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("✨ 增益").set_id("maple_factionbuff_" + uid_s).set_style(dpp::cos_secondary));
        row1.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("🎁 捐贈").set_id("maple_factiondonate_" + uid_s).set_style(dpp::cos_secondary));
        msg.add_component_v2(row1);

        dpp::component row2; row2.set_type(dpp::cot_action_row);
        row2.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("👑 統帥").set_id("maple_factioncommander_" + uid_s + "_0").set_style(dpp::cos_secondary));
        row2.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("🌐 總覽").set_id("maple_factionoverview_" + uid_s).set_style(dpp::cos_secondary));
        row2.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("🔄 改選陣營").set_id("maple_factionpick_" + uid_s).set_style(dpp::cos_primary));
        msg.add_component_v2(row2);

        dpp::component row3; row3.set_type(dpp::cot_action_row);
        row3.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("🚪 退出陣營").set_id("maple_factionleaveconfirm_" + uid_s).set_style(dpp::cos_danger));
        row3.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
        msg.add_component_v2(row3);
    }
    return msg;
}

static dpp::message make_maple_faction_pick_msg(dpp::snowflake uid, uint64_t gid = 0) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    bool has_current = !c.faction_key.empty();
    int64_t cost = has_current ? (MAPLE_FACTION_JOIN_FEE + MAPLE_FACTION_LEAVE_FEE) : MAPLE_FACTION_JOIN_FEE;

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x27, 0xAE, 0x60));
    std::string head = "## 🏳️ 選擇陣營\n";
    head += has_current
        ? ("改選陣營要先退出目前的（" + std::to_string(MAPLE_FACTION_LEAVE_FEE) + " 瘋幣）再加入新的（"
           + std::to_string(MAPLE_FACTION_JOIN_FEE) + " 瘋幣），共 **" + std::to_string(cost) + "** 瘋幣。")
        : ("加入需要 **" + std::to_string(MAPLE_FACTION_JOIN_FEE) + "** 瘋幣入會費。");
    head += "\n🪙 你的瘋幣：**" + std::to_string(c.coins) + "**";
    if (MAPLE_FACTION_GUILD_ALLOWED.count(gid)) {
        std::string names;
        for (auto& f : MAPLE_FACTIONS) if (maple_faction_allowed_in_guild(f.key, gid)) names += (names.empty() ? "" : "、") + f.name;
        head += "\n-# 這個伺服器只能加入：" + names;
    }
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(head));
    container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
        .set_spacing(dpp::sep_small).set_divider(true));

    for (auto& f : MAPLE_FACTIONS) {
        bool is_current = f.key == c.faction_key;
        bool allowed = maple_faction_allowed_in_guild(f.key, gid);
        MapleFactionState st; int members = 0;
        { std::lock_guard<std::mutex> lk(data_mutex);
          st = maple_faction_state_of(f.key);
          members = maple_faction_member_count_locked(f.key); }
        std::string text = "**" + f.name + "**　Lv." + std::to_string(st.level) + "　👥" + std::to_string(members) + " 人";
        if (is_current) text += "　✅ 目前陣營";
        container.add_component_v2(dpp::component()
            .set_type(dpp::cot_section)
            .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text))
            .set_accessory(dpp::component().set_type(dpp::cot_button)
                .set_label(is_current ? "目前陣營" : !allowed ? "🚫 本服不開放" : (has_current ? "改選" : "加入"))
                .set_id("maple_factionjoin_" + uid_s + "_" + f.key)
                .set_style(is_current || !allowed ? dpp::cos_secondary : dpp::cos_success)
                .set_disabled(is_current || !allowed || c.coins < cost)));
    }
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_faction_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

static dpp::message make_maple_faction_leave_confirm_msg(dpp::snowflake uid) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    const MapleFactionDef* f = maple_find_faction(c.faction_key);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE7, 0x4C, 0x3C));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## ⚠️ 退出陣營\n退出「" + (f ? f->name : c.faction_key) + "」需要繳交 **"
                     + std::to_string(MAPLE_FACTION_LEAVE_FEE) + "** 瘋幣退會費。陣營本身的等級/經驗是全服共用，不會因為你退出而改變。確定要退出嗎？"));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("✅ 確定退出（-" + std::to_string(MAPLE_FACTION_LEAVE_FEE) + " 瘋幣）")
        .set_id("maple_factionleaveok_" + uid_s).set_style(dpp::cos_danger)
        .set_disabled(c.coins < MAPLE_FACTION_LEAVE_FEE));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("❌ 取消").set_id("maple_faction_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

// 成員列表（按人數不多，這裡不分頁，直接全部列出）
static const int MAPLE_FACTION_MEMBERS_PAGE_SIZE = 10;

static dpp::message make_maple_faction_members_msg(dpp::snowflake uid, int page = 0) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    const MapleFactionDef* f = maple_find_faction(c.faction_key);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    std::string content = "## 👥 " + (f ? f->name : c.faction_key) + " 成員\n";
    int pages = 1;
    if (c.faction_key.empty()) {
        content = "## 👥 成員\n你目前沒有加入任何陣營。";
    } else {
        std::vector<std::pair<dpp::snowflake,int>> members; // uid, level
        { std::lock_guard<std::mutex> lk(data_mutex);
          for (auto& [mu, mc] : maple_data) if (mc.faction_key == c.faction_key) members.push_back({mu, mc.level}); }
        std::sort(members.begin(), members.end(), [](auto& a, auto& b){ return a.second > b.second; });
        int total = (int)members.size();
        pages = std::max(1, (total + MAPLE_FACTION_MEMBERS_PAGE_SIZE - 1) / MAPLE_FACTION_MEMBERS_PAGE_SIZE);
        if (page < 0) page = 0;
        if (page >= pages) page = pages - 1;
        int start = page * MAPLE_FACTION_MEMBERS_PAGE_SIZE;
        int end   = std::min(start + MAPLE_FACTION_MEMBERS_PAGE_SIZE, total);
        content += "共 **" + std::to_string(total) + "** 人　（第 " + std::to_string(page + 1) + "/" + std::to_string(pages) + " 頁）\n";
        for (int i = start; i < end; i++)
            content += "<@" + std::to_string((uint64_t)members[i].first) + ">　Lv." + std::to_string(members[i].second) + "\n";
    }

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x27, 0xAE, 0x60));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(content));
    msg.add_component_v2(container);

    if (!c.faction_key.empty() && pages > 1) {
        dpp::component nav; nav.set_type(dpp::cot_action_row);
        nav.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("◀ 上一頁").set_id("maple_factionmembers_" + uid_s + "_" + std::to_string(page - 1))
            .set_style(dpp::cos_secondary).set_disabled(page <= 0));
        nav.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("▶ 下一頁").set_id("maple_factionmembers_" + uid_s + "_" + std::to_string(page + 1))
            .set_style(dpp::cos_secondary).set_disabled(page >= pages - 1));
        msg.add_component_v2(nav);
    }

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_faction_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

// 增益顯示：目前陣營技能點分配到哪裡（實際分配由統帥在「統帥」頁面操作）
static dpp::message make_maple_faction_buff_msg(dpp::snowflake uid) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    const MapleFactionDef* f = maple_find_faction(c.faction_key);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    std::string content = "## ✨ 陣營增益\n";
    if (c.faction_key.empty()) {
        content += "你目前沒有加入任何陣營。";
    } else {
        MapleFactionState st;
        dpp::snowflake commander = 0;
        { std::lock_guard<std::mutex> lk(data_mutex);
          st = maple_faction_state_of(c.faction_key);
          commander = maple_faction_commander_locked(c.faction_key); }
        content += "陣營：**" + (f ? f->name : c.faction_key) + "**　Lv. " + std::to_string(st.level) + "\n"
                 + "以下加成只在「冒險」中生效，由統帥自由分配陣營技能點：\n"
                 + "⚔️ 武器攻擊力：+" + std::to_string(st.atk_pts) + "\n"
                 + "📈 經驗加成：+" + std::to_string(st.exp_pts) + "%\n"
                 + "🪙 瘋幣加成：+" + std::to_string(st.coin_pts) + "%\n"
                 + "\n已分配 " + std::to_string(maple_faction_spent_pts(st)) + " / " + std::to_string(st.level) + " 點\n"
                 + (commander != 0 ? ("目前統帥：<@" + std::to_string((uint64_t)commander) + ">") : "目前尚未選出統帥");
    }

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x27, 0xAE, 0x60));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(content));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_faction_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

// 陣營總覽：讓已加入陣營的玩家看到各陣營各自的等級、人數、目前統帥
static dpp::message make_maple_faction_overview_msg(dpp::snowflake uid) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x27, 0xAE, 0x60));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content("## 🌐 陣營總覽"));

    if (c.faction_key.empty()) {
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("你目前沒有加入任何陣營，加入後才能查看陣營總覽。"));
    } else {
        for (auto& f : MAPLE_FACTIONS) {
            MapleFactionState st; int members = 0; dpp::snowflake commander = 0;
            { std::lock_guard<std::mutex> lk(data_mutex);
              st = maple_faction_state_of(f.key);
              members = maple_faction_member_count_locked(f.key);
              commander = maple_faction_commander_locked(f.key); }
            std::string text = "**" + f.name + "**" + (f.key == c.faction_key ? "　（你的陣營）" : "") + "\n"
                     + "Lv. " + std::to_string(st.level) + "　👥 " + std::to_string(members) + " 人　👑 "
                     + (commander != 0 ? ("<@" + std::to_string((uint64_t)commander) + ">") : "尚未選出");
            container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text));
            container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
                .set_spacing(dpp::sep_small).set_divider(true));
        }
    }
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_faction_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

// 統帥：投票 + (統帥限定)陣營技能點分配
// 統帥檢視這個畫面時會多一排「分配陣營技能點」按鈕，元件數比一般成員多；
// 每頁人數要留夠餘裕，不然統帥本人看自己陣營（超過10人、會分頁）時，總元件數會超過 Discord 訊息上限、整則被拒收。
static const int MAPLE_FACTION_COMMANDER_PAGE_SIZE = 6; // 統帥會多兩排分配按鈕，8 人一頁會超過 Discord 40 個元件上限

static dpp::message make_maple_faction_commander_msg(dpp::snowflake uid, int page = 0, const std::string& result_note = "") {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    const MapleFactionDef* f = maple_find_faction(c.faction_key);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    if (c.faction_key.empty()) {
        dpp::component container;
        container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xF1, 0xC4, 0x0F));
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("## 👑 陣營統帥\n你目前沒有加入任何陣營。"));
        msg.add_component_v2(container);
        dpp::component row; row.set_type(dpp::cot_action_row);
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("↩ 返回").set_id("maple_faction_" + uid_s).set_style(dpp::cos_secondary));
        msg.add_component_v2(row);
        return msg;
    }

    MapleFactionState st;
    dpp::snowflake commander = 0;
    int commander_votes = 0;
    std::vector<std::tuple<dpp::snowflake,int,int>> members; // uid, level, votes
    dpp::snowflake my_vote = c.faction_vote_for;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        st = maple_faction_state_of(c.faction_key);
        commander = maple_faction_commander_locked(c.faction_key);
        commander_votes = maple_faction_commander_votes_locked(c.faction_key, commander);
        std::map<dpp::snowflake,int> tally;
        for (auto& [mu, mc] : maple_data)
            if (mc.faction_key == c.faction_key && mc.faction_vote_for != 0) tally[mc.faction_vote_for]++;
        for (auto& [mu, mc] : maple_data)
            if (mc.faction_key == c.faction_key) members.push_back({mu, mc.level, tally.count(mu) ? tally[mu] : 0});
    }
    std::sort(members.begin(), members.end(), [](auto& a, auto& b){ return std::get<2>(a) > std::get<2>(b); });
    bool is_commander = (commander != 0 && uid == commander);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xF1, 0xC4, 0x0F));
    std::string content = "## 👑 " + (f ? f->name : c.faction_key) + " 統帥\n";
    content += commander != 0
        ? ("目前統帥：<@" + std::to_string((uint64_t)commander) + ">　（" + std::to_string(commander_votes) + " 票）")
        : "目前尚未選出統帥（還沒有人投票）";
    content += "\n\n🎯 陣營技能點：已分配 " + std::to_string(maple_faction_spent_pts(st)) + " / " + std::to_string(st.level) + "\n"
             + "⚔️ 武器攻擊力 +" + std::to_string(st.atk_pts) + "　📈 經驗加成 +" + std::to_string(st.exp_pts)
             + "%　🪙 瘋幣加成 +" + std::to_string(st.coin_pts) + "%"
             + "\n-# 每一項最多 " + std::to_string(MAPLE_FACTION_MAX_PTS) + " 點；陣營等級上限 Lv. " + std::to_string(MAPLE_FACTION_MAX_LEVEL);
    if (!result_note.empty()) content += "\n\n" + result_note;
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(content));
    msg.add_component_v2(container);

    if (is_commander) {
        int unspent = maple_faction_unspent_pts(st);
        auto pts_btn = [&](const std::string& label, const std::string& id, bool disabled, dpp::component_style style) {
            return dpp::component().set_type(dpp::cot_button).set_label(label).set_id(id)
                .set_style(style).set_disabled(disabled);
        };
        dpp::component prow; prow.set_type(dpp::cot_action_row);
        prow.add_component(pts_btn("⚔️ 攻擊 -1", "maple_factionptssub_" + uid_s + "_atk", st.atk_pts <= 0, dpp::cos_secondary));
        prow.add_component(pts_btn("⚔️ 攻擊 +1", "maple_factionptsadd_" + uid_s + "_atk", unspent <= 0 || st.atk_pts >= MAPLE_FACTION_MAX_PTS, dpp::cos_primary));
        prow.add_component(pts_btn("📈 經驗 -1", "maple_factionptssub_" + uid_s + "_exp", st.exp_pts <= 0, dpp::cos_secondary));
        prow.add_component(pts_btn("📈 經驗 +1", "maple_factionptsadd_" + uid_s + "_exp", unspent <= 0 || st.exp_pts >= MAPLE_FACTION_MAX_PTS, dpp::cos_primary));
        msg.add_component_v2(prow);
        dpp::component prow2; prow2.set_type(dpp::cot_action_row);
        prow2.add_component(pts_btn("🪙 瘋幣 -1", "maple_factionptssub_" + uid_s + "_coin", st.coin_pts <= 0, dpp::cos_secondary));
        prow2.add_component(pts_btn("🪙 瘋幣 +1", "maple_factionptsadd_" + uid_s + "_coin", unspent <= 0 || st.coin_pts >= MAPLE_FACTION_MAX_PTS, dpp::cos_primary));
        prow2.add_component(pts_btn("✏️ 輸入分配（剩" + std::to_string(unspent) + "）", "maple_factionptsinput_" + uid_s, false, dpp::cos_success));
        prow2.add_component(pts_btn("🔄 全部重置", "maple_factionptsreset_" + uid_s, maple_faction_spent_pts(st) <= 0, dpp::cos_danger));
        msg.add_component_v2(prow2);
    }

    dpp::component vote_container;
    vote_container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x27, 0xAE, 0x60));
    int total = (int)members.size();
    int pages = std::max(1, (total + MAPLE_FACTION_COMMANDER_PAGE_SIZE - 1) / MAPLE_FACTION_COMMANDER_PAGE_SIZE);
    if (page < 0) page = 0;
    if (page >= pages) page = pages - 1;
    int start = page * MAPLE_FACTION_COMMANDER_PAGE_SIZE;
    int end = std::min(start + MAPLE_FACTION_COMMANDER_PAGE_SIZE, total);
    vote_container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("### 🗳️ 投票　（第 " + std::to_string(page + 1) + "/" + std::to_string(pages) + " 頁）\n你目前投給："
                     + (my_vote != 0 ? ("<@" + std::to_string((uint64_t)my_vote) + ">") : "尚未投票")));
    for (int i = start; i < end; i++) {
        auto& [mu, lv, votes] = members[i];
        bool voted_here = (mu == my_vote);
        std::string label_text = "<@" + std::to_string((uint64_t)mu) + ">　Lv." + std::to_string(lv) + "　"
                                + std::to_string(votes) + " 票" + (mu == commander ? "　👑" : "");
        vote_container.add_component_v2(dpp::component()
            .set_type(dpp::cot_section)
            .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(label_text))
            .set_accessory(dpp::component().set_type(dpp::cot_button)
                .set_label(voted_here ? "已投票" : "投票")
                .set_id("maple_factionvote_" + uid_s + "_" + std::to_string((uint64_t)mu))
                .set_style(voted_here ? dpp::cos_secondary : dpp::cos_success)
                .set_disabled(voted_here)));
    }
    msg.add_component_v2(vote_container);

    if (pages > 1) {
        dpp::component nav; nav.set_type(dpp::cot_action_row);
        nav.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("◀ 上一頁").set_id("maple_factioncommander_" + uid_s + "_" + std::to_string(page - 1))
            .set_style(dpp::cos_secondary).set_disabled(page <= 0));
        nav.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("▶ 下一頁").set_id("maple_factioncommander_" + uid_s + "_" + std::to_string(page + 1))
            .set_style(dpp::cos_secondary).set_disabled(page >= pages - 1));
        msg.add_component_v2(nav);
    }

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_faction_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

// 捐贈畫面：每人每週限捐一次，2000瘋幣→陣營+20經驗
static dpp::message make_maple_faction_donate_msg(dpp::snowflake uid, const std::string& result_note = "") {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    const MapleFactionDef* f = maple_find_faction(c.faction_key);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    std::string content = "## 🎁 陣營捐贈\n";
    bool can_donate = false;
    if (c.faction_key.empty()) {
        content += "你目前沒有加入任何陣營。";
    } else {
        bool used = maple_faction_donate_used_this_week(c);
        can_donate = !used && c.coins >= MAPLE_FACTION_DONATE_COST;
        content += "陣營：**" + (f ? f->name : c.faction_key) + "**\n"
                 + "每人每週可以捐贈一次，花費 **" + std::to_string(MAPLE_FACTION_DONATE_COST) + "** 瘋幣，讓陣營 +**"
                 + std::to_string(MAPLE_FACTION_DONATE_EXP) + "** 經驗值。\n"
                 + "🪙 你的瘋幣：**" + std::to_string(c.coins) + "**\n"
                 + "本週狀態：" + (used ? "✅ 已捐贈過" : "尚未捐贈");
    }
    if (!result_note.empty()) content += "\n\n" + result_note;

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x27, 0xAE, 0x60));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(content));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    if (!c.faction_key.empty()) {
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("🎁 捐贈 " + std::to_string(MAPLE_FACTION_DONATE_COST) + " 瘋幣")
            .set_id("maple_factiondonateok_" + uid_s).set_style(dpp::cos_success)
            .set_disabled(!can_donate));
    }
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_faction_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

// ─── 商店 ───────────────────────────────────────────────────────────────────

static std::vector<std::string> maple_eqshop_categories(const MapleCharacter& c, const std::string& mode); // 定義在下方裝備商店區

static dpp::message make_maple_shop_msg(dpp::snowflake uid) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x34, 0x98, 0xDB));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## 🏪 商店\n🪙 瘋幣：**" + std::to_string(c.coins) + "**\n選擇要進入的商店："));
    msg.add_component_v2(container);

    auto wcats = maple_eqshop_categories(c, "weapon");
    auto acats = maple_eqshop_categories(c, "armor");
    std::string wcat0 = wcats.empty() ? "gsword" : wcats.front();
    std::string acat0 = acats.empty() ? "earring" : acats.front();

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("📜 卷軸商店").set_id("maple_scshop_" + uid_s + "_0").set_style(dpp::cos_primary));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🎁 特殊商店").set_id("maple_tokenshop_" + uid_s).set_style(dpp::cos_secondary));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🗡️ 武器商店").set_id("maple_eqshop_" + uid_s + "_weapon_" + wcat0 + "_0").set_style(dpp::cos_secondary));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🛡️ 防具商店").set_id("maple_eqshop_" + uid_s + "_armor_" + acat0 + "_0").set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    dpp::component nav; nav.set_type(dpp::cot_action_row);
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(nav);

    return msg;
}

// ─── 特殊商店（籌碼 → 瘋幣兌換 ＋ 付費能力值重製）─────────────────────────────
static const int64_t MAPLE_TOKEN_WEEKLY_CAP = 40000; // 每週最多可用多少籌碼兌換
static const int     MAPLE_TOKEN_RATE_NUM   = 4;     // 瘋幣 = 籌碼 × num / den（之後可調比值）
static const int     MAPLE_TOKEN_RATE_DEN   = 1;
static const int64_t MAPLE_AP_BUYRESET_COST = 10000; // 付費能力值重製：每次 10000 瘋幣，可重複購買
static const int64_t MAPLE_SP_BUYRESET_COST = 10000; // 付費技能點數重製：每次 10000 瘋幣，可重複購買
static const int64_t MAPLE_COIN_TO_CHIP_RATE = 200;  // 瘋幣換籌碼：200 瘋幣換 1 籌碼，目前沒有週上限

// 每週二早上08:00(UTC+8) = 週二00:00 UTC 重置；1970-01-01(週四)往後推5天剛好是週二00:00 UTC
static int64_t maple_token_week_now()             { return ((int64_t)time(nullptr) - 5 * 86400) / 604800; }
static int64_t maple_token_coins_for(int64_t chips) { return chips * MAPLE_TOKEN_RATE_NUM / MAPLE_TOKEN_RATE_DEN; }
static int64_t maple_token_week_spent(const MapleCharacter& c) {
    return c.token_week_id == maple_token_week_now() ? c.token_week_spent : 0;
}
static int64_t maple_token_remaining(const MapleCharacter& c) {
    int64_t r = MAPLE_TOKEN_WEEKLY_CAP - maple_token_week_spent(c);
    return r < 0 ? 0 : r;
}
// 瘋幣換籌碼：傳入想換到的籌碼數，回傳要扣的瘋幣（無週上限）
static int64_t maple_coins_for_chips(int64_t chips) { return chips * MAPLE_COIN_TO_CHIP_RATE; }

static dpp::message make_maple_tokenshop_msg(dpp::snowflake uid) {
    int64_t chips = get_chips(uid);
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);

    int64_t spent = maple_token_week_spent(c);
    int64_t remain = maple_token_remaining(c);

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xF1, 0xC4, 0x0F));
    std::string body = "## 🎁 特殊商店\n"
        "💰 你的籌碼：**" + std::to_string(chips) + "**　🪙 你的瘋幣：**" + std::to_string(c.coins) + "**\n\n"
        "**🪙 籌碼兌換瘋幣**\n"
        "比值 " + std::to_string(MAPLE_TOKEN_RATE_DEN) + " : " + std::to_string(MAPLE_TOKEN_RATE_NUM) + "（籌碼 : 瘋幣）\n"
        "📅 本週已兌換：**" + std::to_string(spent) + " / " + std::to_string(MAPLE_TOKEN_WEEKLY_CAP) + "** 籌碼（剩 **" + std::to_string(remain) + "**）";
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(body));
    container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
        .set_spacing(dpp::sep_small).set_divider(true));
    container.add_component_v2(dpp::component()
        .set_type(dpp::cot_section)
        .add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("**🔄 能力值重製**\n把已分配的力量／敏捷／智力／幸運全部歸零重新分配（可重複購買，不佔用免費的一次）\n🪙 "
                         + std::to_string(MAPLE_AP_BUYRESET_COST) + " 瘋幣"))
        .set_accessory(dpp::component().set_type(dpp::cot_button)
            .set_label("重製").set_id("maple_apbuyreset_" + uid_s)
            .set_style(dpp::cos_danger)
            .set_disabled(c.coins < MAPLE_AP_BUYRESET_COST || maple_is_adventuring(c))));
    container.add_component_v2(dpp::component()
        .set_type(dpp::cot_section)
        .add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("**🔄 技能點數重製**\n把已學會的技能全部歸零、點數全部退還重新分配（可重複購買，不佔用免費的一次）\n🪙 "
                         + std::to_string(MAPLE_SP_BUYRESET_COST) + " 瘋幣"))
        .set_accessory(dpp::component().set_type(dpp::cot_button)
            .set_label("重製").set_id("maple_spbuyreset_" + uid_s)
            .set_style(dpp::cos_danger)
            .set_disabled(c.coins < MAPLE_SP_BUYRESET_COST)));
    {
        int bought_times = c.raid_week_id == maple_raid_week_now() ? c.raid_week_extra : 0;
        bool maxed = bought_times >= MAPLE_RAID_EXTRA_ATTEMPT_MAX_BUYS;
        int64_t next_price = maple_raid_extra_attempt_price(bought_times);
        container.add_component_v2(dpp::component()
            .set_type(dpp::cot_section)
            .add_component_v2(dpp::component().set_type(dpp::cot_text_display)
                .set_content("**🎫 突襲首領額外次數**\n每次花瘋幣可多打 1 場突襲首領（一週最多買 "
                             + std::to_string(MAPLE_RAID_EXTRA_ATTEMPT_MAX_BUYS) + " 次，前2次每次10000、後2次每次50000）\n本週已挑戰："
                             + std::to_string(maple_raid_week_used(c)) + " / " + std::to_string(maple_raid_week_allowed(c))
                             + "　已購買：" + std::to_string(bought_times) + " / " + std::to_string(MAPLE_RAID_EXTRA_ATTEMPT_MAX_BUYS)
                             + (maxed ? "" : ("\n🪙 下一次：" + std::to_string(next_price) + " 瘋幣"))))
            .set_accessory(dpp::component().set_type(dpp::cot_button)
                .set_label(maxed ? "本週已買滿" : "購買")
                .set_id("maple_raidbuyattempt_" + uid_s)
                .set_style(dpp::cos_primary)
                .set_disabled(maxed || c.coins < next_price)));
    }
    // 潛能方塊兌換（象徵／備用副武器）放到獨立頁面，這則訊息的元件數已經接近 Discord 上限 40 個
    container.add_component_v2(dpp::component()
        .set_type(dpp::cot_section)
        .add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("**🔮 潛能方塊兌換**\n用狼王／女皇／炎魔象徵，或備用副武器換潛能方塊"))
        .set_accessory(dpp::component().set_type(dpp::cot_button)
            .set_label("前往").set_id("maple_cubeexpage_" + uid_s)
            .set_style(dpp::cos_primary)));
    // NPC 商店（女神使徒）：用炎魔硬幣換東西，獨立一頁（理由同上，元件數量接近上限）
    container.add_component_v2(dpp::component()
        .set_type(dpp::cot_section)
        .add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("**👸 女神使徒商店**\n用炎魔硬幣換殘暴炎魔頭盔、炎珠"))
        .set_accessory(dpp::component().set_type(dpp::cot_button)
            .set_label("前往").set_id("maple_npcshop_" + uid_s)
            .set_style(dpp::cos_primary)));
    msg.add_component_v2(container);

    static const int64_t opts[] = {1000, 5000, 10000, 20000};
    dpp::component row; row.set_type(dpp::cot_action_row);
    for (int64_t a : opts) {
        bool ok = a <= remain && a <= chips;
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("兌換 " + std::to_string(a))
            .set_id("maple_tokenex_" + uid_s + "_" + std::to_string(a))
            .set_style(dpp::cos_success).set_disabled(!ok));
    }
    msg.add_component_v2(row);

    dpp::component row2; row2.set_type(dpp::cot_action_row);
    {
        int64_t mx = std::min(remain, chips);
        // 用獨立的 id（金額由伺服器端算），避免 mx 剛好等於上面某個預設值時 custom_id 撞號被 Discord 拒收
        row2.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label(mx > 0 ? "兌換上限 " + std::to_string(mx) : "額度已用完")
            .set_id("maple_tokenexmax_" + uid_s)
            .set_style(dpp::cos_primary).set_disabled(mx <= 0));
    }
    msg.add_component_v2(row2);

    dpp::component container2;
    container2.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xF1, 0xC4, 0x0F));
    container2.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("**🪙 瘋幣兌換籌碼**\n比值 " + std::to_string(MAPLE_COIN_TO_CHIP_RATE) + " : 1（瘋幣 : 籌碼），沒有週上限"));
    msg.add_component_v2(container2);

    static const int64_t coin_opts[] = {10, 50, 100, 200}; // 想換到的籌碼數
    dpp::component row3; row3.set_type(dpp::cot_action_row);
    for (int64_t chip_amt : coin_opts) {
        bool ok = c.coins >= maple_coins_for_chips(chip_amt);
        row3.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("兌換 " + std::to_string(chip_amt) + " 籌碼")
            .set_id("maple_coinex_" + uid_s + "_" + std::to_string(chip_amt))
            .set_style(dpp::cos_success).set_disabled(!ok));
    }
    msg.add_component_v2(row3);

    dpp::component row4; row4.set_type(dpp::cot_action_row);
    {
        int64_t mx_chips = c.coins / MAPLE_COIN_TO_CHIP_RATE;
        row4.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label(mx_chips > 0 ? "兌換上限 " + std::to_string(mx_chips) + " 籌碼" : "瘋幣不足")
            .set_id("maple_coinexmax_" + uid_s)
            .set_style(dpp::cos_primary).set_disabled(mx_chips <= 0));
    }
    row4.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回商店").set_id("maple_shop_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row4);

    return msg;
}

// ─── 女神使徒商店（NPC，用炎魔硬幣兌換）────────────────────────────────────────
static const int MAPLE_NPC_HELMET_COIN_COST = 50; // 殘暴炎魔頭盔：50 個炎魔硬幣
static const int MAPLE_NPC_ORB_COIN_COST    = 15; // 炎珠：15 個炎魔硬幣
static int maple_flame_coin_count(const MapleCharacter& c) {
    auto it = c.equipment.find("mat_flame_demon_coin");
    return it != c.equipment.end() ? it->second : 0;
}

static dpp::message make_maple_npcshop_msg(dpp::snowflake uid, const std::string& result = "") {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    int coins = maple_flame_coin_count(c);

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    std::string thumb = attach_local_image(msg, "assets/job4/stage3b.png"); // 女神使徒

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xF1, 0xC4, 0x0F));
    container.add_component_v2(v2_section(
        "## 👸 女神使徒商店\n「想要好東西？先拿炎魔硬幣來。」\n🪙 持有炎魔硬幣：**" + std::to_string(coins) + "** 個"
        + (result.empty() ? "" : "\n\n" + result), thumb));
    container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
        .set_spacing(dpp::sep_small).set_divider(true));

    container.add_component_v2(dpp::component()
        .set_type(dpp::cot_section)
        .add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("**殘暴炎魔頭盔**　🪙 " + std::to_string(MAPLE_NPC_HELMET_COIN_COST) + " 個炎魔硬幣\n"
                         "Lv.100、全職業，全屬性+15，可強化 10 次"))
        .set_accessory(dpp::component().set_type(dpp::cot_button)
            .set_label("兌換").set_id("maple_npcbuy_" + uid_s + "_helmet")
            .set_style(dpp::cos_success).set_disabled(coins < MAPLE_NPC_HELMET_COIN_COST)));
    container.add_component_v2(dpp::component()
        .set_type(dpp::cot_section)
        .add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("**炎珠**　🪙 " + std::to_string(MAPLE_NPC_ORB_COIN_COST) + " 個炎魔硬幣\n"
                         "卷軸，只能用在殘暴炎魔頭盔／混沌炎魔頭盔。使用後力量／敏捷／智力／幸運四個屬性各自隨機 +6 ~ -2，"
                         "並消耗 1 次卷軸使用次數"))
        .set_accessory(dpp::component().set_type(dpp::cot_button)
            .set_label("兌換").set_id("maple_npcbuy_" + uid_s + "_orb")
            .set_style(dpp::cos_success).set_disabled(coins < MAPLE_NPC_ORB_COIN_COST)));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回特殊商店").set_id("maple_tokenshop_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

// 潛能方塊兌換頁：象徵三種各一個區塊；備用副武器改用一排排小按鈕（最多12種，5個一排），避免超過 40 個元件
// 有潛能／強化過的備用副武器（enh_items 裡、沒穿在身上的），兌換頁跟確認頁共用
static std::vector<const MapleEnhItem*> maple_spare_enh_offhands(const MapleCharacter& c) {
    std::vector<const MapleEnhItem*> out;
    for (auto& e : c.enh_items) {
        const MapleItemDef* it = maple_find_item(e.base_key);
        if (it && it->slot == "offhand" && !maple_enh_is_equipped(c, e.id)) out.push_back(&e);
    }
    return out;
}
// 強化副武器的簡短名稱：「史詩 雙刀 +3 #12」
static std::string maple_enh_offhand_label(const MapleEnhItem& e) {
    const MapleItemDef* it = maple_find_item(e.base_key);
    std::string s;
    if (e.pot1_type >= 0 || e.pot2_type >= 0 || e.pot3_type >= 0)
        s += std::string(MAPLE_POT_GRADE_NAME[std::clamp(e.pot_grade, 0, 3)]) + " ";
    s += it ? it->name : e.base_key;
    if (e.enh_count > 0) s += " +" + std::to_string(e.enh_count);
    s += " #" + std::to_string(e.id);
    return s;
}

static dpp::message make_maple_cubeex_msg(dpp::snowflake uid, const std::string& result = "") {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    int cubes = c.equipment.count("potential_cube") ? c.equipment.at("potential_cube") : 0;

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x9B, 0x59, 0xB6));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## 🔮 潛能方塊兌換\n目前持有潛能方塊：**" + std::to_string(cubes) + "** 顆"
                     + (result.empty() ? "" : "\n" + result)));

    struct TokenRow { const char* key; const char* name; int rate; const char* btn; };
    const TokenRow tokens[] = {
        {"mat_wolf_king_token",   "狼王象徵", MAPLE_WOLF_TOKEN_CUBE_RATE,    "maple_wolftokenex_"},
        {"mat_empress_token",     "女皇象徵", MAPLE_EMPRESS_TOKEN_CUBE_RATE, "maple_empresstokenex_"},
        {"mat_flame_demon_token", "炎魔象徵", MAPLE_FLAME_TOKEN_CUBE_RATE,   "maple_flametokenex_"},
    };
    for (auto& t : tokens) {
        int n = c.equipment.count(t.key) ? c.equipment.at(t.key) : 0;
        container.add_component_v2(dpp::component()
            .set_type(dpp::cot_section)
            .add_component_v2(dpp::component().set_type(dpp::cot_text_display)
                .set_content("**" + std::string(t.name) + "**　1 個 → " + std::to_string(t.rate) + " 顆　持有：" + std::to_string(n) + " 個"))
            .set_accessory(dpp::component().set_type(dpp::cot_button)
                .set_label("兌換").set_id(std::string(t.btn) + uid_s)
                .set_style(dpp::cos_primary).set_disabled(n <= 0)));
    }

    std::vector<std::pair<const MapleItemDef*, int>> ohs;
    for (auto& [k, n] : c.equipment) {
        if (n <= 0) continue;
        const MapleItemDef* it = maple_find_item(k);
        if (it && it->slot == "offhand") ohs.push_back({it, n});
    }
    std::string oh_text = "**🔄 備用副武器**（10等新手訓練用 1 個 → " + std::to_string(MAPLE_OFFHAND_CUBE_RATE_TRAINEE)
                        + " 顆，30等 1 個 → " + std::to_string(MAPLE_OFFHAND_CUBE_RATE_REAL) + " 顆，按一下換 1 個）";
    if (ohs.empty()) oh_text += "\n（背包裡沒有備用副武器）";
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(oh_text));
    for (size_t i = 0; i < ohs.size(); i += 5) {
        dpp::component r; r.set_type(dpp::cot_action_row);
        for (size_t j = i; j < ohs.size() && j < i + 5; j++)
            r.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label(ohs[j].first->name + " ×" + std::to_string(ohs[j].second))
                .set_id("maple_ohcubeex_" + uid_s + "_" + ohs[j].first->key)
                .set_style(dpp::cos_primary));
        container.add_component_v2(r);
    }

    // 有潛能／強化過的副武器：兌換數量一樣，但按下去會先跳確認頁（換掉會失去潛能和強化）
    // 元件上限 40：這區最多 1 段文字＋1 排 5 顆按鈕
    auto enh_ohs = maple_spare_enh_offhands(c);
    if (!enh_ohs.empty()) {
        const size_t SHOW = 5;
        std::string t = "**✨ 有潛能／強化過的副武器**（數量跟上面一樣，按下去會先確認）";
        if (enh_ohs.size() > SHOW)
            t += "\n-# 只顯示前 " + std::to_string(SHOW) + " 件，換掉之後會顯示剩下的 " + std::to_string(enh_ohs.size() - SHOW) + " 件";
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(t));
        dpp::component r; r.set_type(dpp::cot_action_row);
        for (size_t j = 0; j < enh_ohs.size() && j < SHOW; j++)
            r.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label(maple_enh_offhand_label(*enh_ohs[j]))
                .set_id("maple_ohenhcube_" + uid_s + "_" + std::to_string(enh_ohs[j]->id))
                .set_style(dpp::cos_secondary));
        container.add_component_v2(r);
    }
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回特殊商店").set_id("maple_tokenshop_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

// 強化副武器換方塊的確認頁：列出會失去的潛能／強化，按「確定」才真的換
static dpp::message make_maple_ohenhcube_confirm_msg(dpp::snowflake uid, int enh_id) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    const MapleEnhItem* e = maple_find_enh(c, enh_id);
    const MapleItemDef* it = e ? maple_find_item(e->base_key) : nullptr;
    if (!e || !it || it->slot != "offhand" || maple_enh_is_equipped(c, enh_id))
        return make_maple_cubeex_msg(uid, "❌ 找不到這件副武器（可能已經換掉、交易掉或穿在身上）。");

    int rate = maple_offhand_cube_rate(*it);
    std::string t = "## ⚠️ 確定要把這件副武器換成潛能方塊嗎？\n";
    t += "**" + maple_enh_offhand_label(*e) + "**\n";
    bool has_pot = (e->pot1_type >= 0 || e->pot2_type >= 0 || e->pot3_type >= 0);
    if (has_pot) {
        t += "\n🔮 潛能（" + std::string(MAPLE_POT_GRADE_NAME[std::clamp(e->pot_grade, 0, 3)]) + "）\n";
        t += "　• " + maple_pot_line_text(e->pot1_type, e->pot1_value, e->pot1_sub) + "\n";
        t += "　• " + maple_pot_line_text(e->pot2_type, e->pot2_value, e->pot2_sub) + "\n";
        t += "　• " + maple_pot_line_text(e->pot3_type, e->pot3_value, e->pot3_sub) + "\n";
    }
    if (e->slots_used > 0)
        t += "\n📜 卷軸：成功 " + std::to_string(e->enh_count) + " 次／已用 " + std::to_string(e->slots_used) + " 次\n";
    t += "\n換掉後會得到 💎 **" + std::to_string(rate) + "** 顆潛能方塊（跟一般副武器一樣）。\n";
    t += "**潛能和強化會全部消失，換了就不能復原。**";

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE7, 0x4C, 0x3C));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(t));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("⚠️ 確定換成 " + std::to_string(rate) + " 顆方塊")
        .set_id("maple_ohenhcubeok_" + uid_s + "_" + std::to_string(enh_id)).set_style(dpp::cos_danger));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 取消").set_id("maple_cubeexpage_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

// 「兌換上限」二階段確認：先顯示實際金額再讓玩家確定，避免誤觸一次兌換掉全部籌碼/瘋幣
static dpp::message make_maple_tokenexmax_confirm_msg(dpp::snowflake uid) {
    std::string uid_s = std::to_string((uint64_t)uid);
    MapleCharacter c = maple_get_or_create(uid);
    int64_t chips = get_chips(uid);
    int64_t remain = maple_token_remaining(c);
    int64_t amount = std::min(remain, chips);
    int64_t coins_get = maple_token_coins_for(amount);

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE7, 0x4C, 0x3C));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## ⚠️ 確認兌換上限\n用 **" + std::to_string(amount) + "** 籌碼兌換 **"
                     + std::to_string(coins_get) + "** 瘋幣。確定嗎？"));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label(amount > 0 ? "✅ 確定兌換" : "沒有可兌換的額度")
        .set_id("maple_tokenexmaxok_" + uid_s).set_style(dpp::cos_success).set_disabled(amount <= 0));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("❌ 取消").set_id("maple_tokenshop_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

static dpp::message make_maple_coinexmax_confirm_msg(dpp::snowflake uid) {
    std::string uid_s = std::to_string((uint64_t)uid);
    MapleCharacter c = maple_get_or_create(uid);
    int64_t mx_chips = c.coins / MAPLE_COIN_TO_CHIP_RATE;
    int64_t cost = maple_coins_for_chips(mx_chips);

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE7, 0x4C, 0x3C));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## ⚠️ 確認兌換上限\n用 **" + std::to_string(cost) + "** 瘋幣兌換 **"
                     + std::to_string(mx_chips) + "** 籌碼。確定嗎？"));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label(mx_chips > 0 ? "✅ 確定兌換" : "瘋幣不足")
        .set_id("maple_coinexmaxok_" + uid_s).set_style(dpp::cos_success).set_disabled(mx_chips <= 0));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("❌ 取消").set_id("maple_tokenshop_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

static dpp::message make_maple_apbuyreset_confirm_msg(dpp::snowflake uid) {
    std::string uid_s = std::to_string((uint64_t)uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE7, 0x4C, 0x3C));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## ⚠️ 付費能力值重製\n花費 **" + std::to_string(MAPLE_AP_BUYRESET_COST)
                     + "** 瘋幣，把力量／敏捷／智力／幸運全部歸零重新分配。確定嗎？"));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("✅ 確定（-" + std::to_string(MAPLE_AP_BUYRESET_COST) + " 瘋幣）")
        .set_id("maple_apbuyresetok_" + uid_s).set_style(dpp::cos_danger));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("❌ 取消").set_id("maple_tokenshop_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

static dpp::message make_maple_spbuyreset_confirm_msg(dpp::snowflake uid) {
    std::string uid_s = std::to_string((uint64_t)uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE7, 0x4C, 0x3C));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## ⚠️ 付費技能點數重製\n花費 **" + std::to_string(MAPLE_SP_BUYRESET_COST)
                     + "** 瘋幣，把已學會的技能全部歸零、點數全部退還重新分配。確定嗎？"));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("✅ 確定（-" + std::to_string(MAPLE_SP_BUYRESET_COST) + " 瘋幣）")
        .set_id("maple_spbuyresetok_" + uid_s).set_style(dpp::cos_danger));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("❌ 取消").set_id("maple_tokenshop_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

static const int MAPLE_SCSHOP_PAGE_SIZE = 6;

// 卷軸商店實際上架的清單（排除 shop=false 的卷軸，那些要用其他方式取得）
static std::vector<const MapleScrollDef*> maple_scshop_list() {
    std::vector<const MapleScrollDef*> out;
    for (auto& s : MAPLE_SCROLLS) if (s.shop) out.push_back(&s);
    return out;
}

static dpp::message make_maple_scshop_msg(dpp::snowflake uid, int page) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    auto list = maple_scshop_list();
    int total = (int)list.size();
    int pages = (total + MAPLE_SCSHOP_PAGE_SIZE - 1) / MAPLE_SCSHOP_PAGE_SIZE;
    if (page < 0) page = 0;
    if (page >= pages) page = pages - 1;
    int start = page * MAPLE_SCSHOP_PAGE_SIZE;
    int end   = std::min(start + MAPLE_SCSHOP_PAGE_SIZE, total);

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x34, 0x98, 0xDB));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## 📜 卷軸商店（" + std::to_string(page + 1) + "/" + std::to_string(pages) + "）\n"
                     "🪙 瘋幣：**" + std::to_string(c.coins) + "**"));
    container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
        .set_spacing(dpp::sep_small).set_divider(true));

    for (int i = start; i < end; i++) {
        const MapleScrollDef& s = *list[i];
        int owned = c.scrolls.count(s.key) ? c.scrolls.at(s.key) : 0;
        std::string text = "**" + s.name + "**\n"
                         + "適用：" + s.applies_to + "　成功率 " + std::to_string(s.rate) + "%\n"
                         + "效果：" + maple_scroll_effect_text(s) + "\n"
                         + "💰 " + std::to_string(s.price) + " 瘋幣" + (owned > 0 ? "　（持有 " + std::to_string(owned) + "）" : "");
        container.add_component_v2(dpp::component()
            .set_type(dpp::cot_section)
            .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text))
            .set_accessory(dpp::component().set_type(dpp::cot_button)
                .set_label("購買").set_id("maple_scbuy_" + uid_s + "_" + s.key)
                .set_style(dpp::cos_success).set_disabled(c.coins < s.price)));
    }
    msg.add_component_v2(container);

    dpp::component nav; nav.set_type(dpp::cot_action_row);
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("◀ 上一頁").set_id("maple_scshop_" + uid_s + "_" + std::to_string(page - 1))
        .set_style(dpp::cos_secondary).set_disabled(page <= 0));
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("▶ 下一頁").set_id("maple_scshop_" + uid_s + "_" + std::to_string(page + 1))
        .set_style(dpp::cos_secondary).set_disabled(page >= pages - 1));
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回商店").set_id("maple_shop_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(nav);

    return msg;
}

static dpp::message make_maple_scbuy_confirm_msg(dpp::snowflake uid, const std::string& scroll_key) {
    std::string uid_s = std::to_string((uint64_t)uid);
    const MapleScrollDef* s = maple_find_scroll(scroll_key);
    MapleCharacter c = maple_get_or_create(uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xF1, 0xC4, 0x0F));
    int64_t max_afford = 0;
    if (s) {
        max_afford = s->price > 0 ? std::min((int64_t)999, c.coins / s->price) : 0;
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("## 🛒 確認購買\n**" + s->name + "**\n效果：" + maple_scroll_effect_text(*s)
                        + "\n單價 **" + std::to_string(s->price) + "** 瘋幣　持有瘋幣：**" + std::to_string(c.coins) + "**\n"
                        + "選擇購買數量："));
    } else {
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content("## ❌ 找不到這個卷軸"));
    }
    msg.add_component_v2(container);

    if (s) {
        static const int64_t QOPTS[] = {1, 5, 10, 50};
        dpp::component row; row.set_type(dpp::cot_action_row);
        for (int64_t q : QOPTS) {
            row.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("×" + std::to_string(q) + "（" + std::to_string(q * s->price) + "）")
                .set_id("maple_scbuyok_" + uid_s + "_" + scroll_key + "_" + std::to_string(q))
                .set_style(dpp::cos_success)
                .set_disabled(q > max_afford));
        }
        msg.add_component_v2(row);

        dpp::component row2; row2.set_type(dpp::cot_action_row);
        // 「買到上限」用獨立 id、數量伺服器端算，避免剛好等於上面某個固定量時 custom_id 撞號
        row2.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label(max_afford > 0 ? "買到上限 ×" + std::to_string(max_afford) : "瘋幣不足")
            .set_id("maple_scbuymax_" + uid_s + "_" + scroll_key)
            .set_style(dpp::cos_primary).set_disabled(max_afford <= 0));
        row2.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("❌ 取消").set_id("maple_scshop_" + uid_s + "_0").set_style(dpp::cos_secondary));
        msg.add_component_v2(row2);
    } else {
        dpp::component row; row.set_type(dpp::cot_action_row);
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("↩ 返回").set_id("maple_scshop_" + uid_s + "_0").set_style(dpp::cos_secondary));
        msg.add_component_v2(row);
    }

    return msg;
}

// 「買到上限」二階段確認：先顯示實際數量與總花費再讓玩家確定，避免誤觸一次花光瘋幣
static dpp::message make_maple_scbuymax_confirm_msg(dpp::snowflake uid, const std::string& scroll_key) {
    std::string uid_s = std::to_string((uint64_t)uid);
    const MapleScrollDef* s = maple_find_scroll(scroll_key);
    MapleCharacter c = maple_get_or_create(uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    int64_t max_afford = 0;
    std::string body;
    if (!s) {
        body = "## ❌ 找不到這個卷軸";
    } else {
        max_afford = s->price > 0 ? std::min((int64_t)999, c.coins / s->price) : 0;
        int64_t cost = max_afford * s->price;
        body = "## ⚠️ 確認買到上限\n**" + s->name + "** ×" + std::to_string(max_afford)
             + "　共 **" + std::to_string(cost) + "** 瘋幣。確定嗎？";
    }
    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE7, 0x4C, 0x3C));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(body));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    if (s) {
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label(max_afford > 0 ? "✅ 確定購買 ×" + std::to_string(max_afford) : "瘋幣不足")
            .set_id("maple_scbuymaxok_" + uid_s + "_" + scroll_key)
            .set_style(dpp::cos_success).set_disabled(max_afford <= 0));
    }
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("❌ 取消").set_id("maple_scbuy_" + uid_s + "_" + scroll_key).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

// ─── 裝備商店 ───────────────────────────────────────────────────────────────
// 分類切換：本職業的各武器類型 + 耳環（所有人）。之後防具再擴充。

// 裝備商店分兩館：mode="weapon" 顯示本職業武器類型；mode="armor" 顯示 耳環＋頭盔/套服/手套/鞋子
static std::vector<std::string> maple_eqshop_categories(const MapleCharacter& c, const std::string& mode) {
    (void)c;
    std::vector<std::string> cats;
    if (mode == "weapon") {
        // 不分職業，全部武器類型都看得到（能不能裝備由裝備當下的限制判斷）
        for (auto& wt : MAPLE_WEAPON_TYPES) cats.push_back(wt.type_key);
    } else {
        cats.push_back("earring");
        for (auto& ar : MAPLE_ARMORS) cats.push_back(ar.slot);
        // 副武器不上架商店（price=0），不列入分類清單
    }
    return cats;
}
// 某件裝備屬於哪一館
static std::string maple_eqshop_mode_of_item(const MapleItemDef& it) {
    return it.slot == "weapon" ? "weapon" : "armor";
}
static std::string maple_eqshop_cat_label(const std::string& cat) {
    if (cat == "earring") return "耳環";
    for (auto& wt : MAPLE_WEAPON_TYPES) if (wt.type_key == cat) return wt.type_cn;
    for (auto& ar : MAPLE_ARMORS)       if (ar.slot     == cat) return ar.slot_cn;
    for (auto& oh : MAPLE_OFFHANDS)     if (oh.key_prefix == cat) return oh.name;
    return cat;
}
// 某件裝備屬於哪個分類 key
static std::string maple_cat_of_item(const MapleItemDef& it) {
    if (it.slot == "earring") return "earring";
    for (auto& ar : MAPLE_ARMORS) if (ar.slot == it.slot) return it.slot;
    if (it.slot == "offhand")
        for (auto& oh : MAPLE_OFFHANDS) if (it.key.rfind(oh.key_prefix + "_", 0) == 0) return oh.key_prefix;
    for (auto& wt : MAPLE_WEAPON_TYPES) if (wt.type_cn == it.weapon_type) return wt.type_key;
    return "earring";
}

static std::vector<const MapleItemDef*> maple_eqshop_list(const std::string& cat) {
    std::vector<const MapleItemDef*> out;
    if (cat == "earring") {
        for (auto& it : MAPLE_ITEMS)
            if (it.slot == "earring" && it.price > 0 && it.shop) out.push_back(&it);
        return out;
    }
    for (auto& ar : MAPLE_ARMORS) {
        if (ar.slot != cat) continue;
        for (auto& it : MAPLE_ITEMS)
            if (it.slot == cat && it.price > 0 && it.shop) out.push_back(&it);
        return out;
    }
    for (auto& oh : MAPLE_OFFHANDS) {
        if (oh.key_prefix != cat) continue;
        for (auto& it : MAPLE_ITEMS)
            if (it.slot == "offhand" && it.key.rfind(cat + "_", 0) == 0 && it.price > 0 && it.shop) out.push_back(&it);
        return out;
    }
    std::string cn = maple_eqshop_cat_label(cat);
    for (auto& it : MAPLE_ITEMS) {
        if (it.slot != "weapon" || it.price <= 0 || !it.shop) continue;
        if (it.weapon_type != cn) continue;
        out.push_back(&it);
    }
    return out;
}

static const int MAPLE_EQSHOP_PAGE_SIZE = 5;

static dpp::message make_maple_eqshop_msg(dpp::snowflake uid, const std::string& mode_in,
                                          const std::string& cat_in, int page) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);

    std::string mode = (mode_in == "weapon") ? "weapon" : "armor";
    auto cats = maple_eqshop_categories(c, mode);
    std::string cat = cat_in;
    if (std::find(cats.begin(), cats.end(), cat) == cats.end())
        cat = cats.empty() ? (mode == "weapon" ? "gsword" : "earring") : cats.front();

    auto list = maple_eqshop_list(cat);
    int total = (int)list.size();
    int pages = total > 0 ? (total + MAPLE_EQSHOP_PAGE_SIZE - 1) / MAPLE_EQSHOP_PAGE_SIZE : 1;
    if (page < 0) page = 0;
    if (page >= pages) page = pages - 1;

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    std::string shop_name = mode == "weapon" ? "🗡️ 武器商店" : "🛡️ 防具商店";
    dpp::component header;
    header.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x34, 0x98, 0xDB));
    header.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## " + shop_name + " — " + maple_eqshop_cat_label(cat)
                     + "（" + std::to_string(page + 1) + "/" + std::to_string(pages) + "）\n"
                     "🪙 瘋幣：**" + std::to_string(c.coins) + "**"));
    msg.add_component_v2(header);

    // 下拉選單：選擇武器種類 / 裝備部位
    if (!cats.empty()) {
        dpp::component sel_row; sel_row.set_type(dpp::cot_action_row);
        dpp::component sel;
        sel.set_type(dpp::cot_selectmenu).set_id("maple_eqshopsel_" + uid_s + "_" + mode)
            .set_placeholder(mode == "weapon" ? "選擇武器種類" : "選擇裝備部位");
        for (auto& k : cats)
            sel.add_select_option(dpp::select_option(maple_eqshop_cat_label(k), k).set_default(k == cat));
        sel_row.add_component(sel);
        msg.add_component_v2(sel_row);
    }

    if (total == 0) {
        dpp::component box;
        box.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x95, 0x95, 0x95));
        box.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("這個分類目前沒有可購買的裝備。"));
        msg.add_component_v2(box);
    } else {
        dpp::component itembox;
        itembox.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x34, 0x98, 0xDB));
        int start = page * MAPLE_EQSHOP_PAGE_SIZE;
        int end   = std::min(start + MAPLE_EQSHOP_PAGE_SIZE, total);
        for (int i = start; i < end; i++) {
            const MapleItemDef& it = *list[i];
            int owned = c.equipment.count(it.key) ? c.equipment.at(it.key) : 0;
            std::string pb;
            if (it.str_bonus) pb += " 力量+" + std::to_string(it.str_bonus);
            if (it.dex_bonus) pb += " 敏捷+" + std::to_string(it.dex_bonus);
            if (it.int_bonus) pb += " 智力+" + std::to_string(it.int_bonus);
            if (it.luk_bonus) pb += " 幸運+" + std::to_string(it.luk_bonus);
            std::string gb;
            if (it.primary_generic)   gb += " 主屬性+" + std::to_string(it.primary_generic);
            if (it.secondary_generic) gb += " 副屬性+" + std::to_string(it.secondary_generic);
            std::string text = "**" + it.name + "**　ID:`" + std::to_string(it.item_id) + "`\n";
            if (it.slot == "weapon")
                text += "⚔️ 攻擊力 " + std::to_string(it.atk_bonus)
                      + "　⚡ " + maple_atk_speed_name(it.atk_speed_sec) + pb + "\n"
                      + "限制：Lv." + std::to_string(it.level_req)
                      + "／副屬性 " + std::to_string(it.secondary_req) + "\n";
            else if (it.slot == "earring")
                text += "無限制　無加成\n";
            else {  // 防具／副武器
                text += "限制：Lv." + std::to_string(it.level_req)
                      + "／副屬性 " + std::to_string(it.secondary_req)
                      + (gb.empty() ? "　無加成" : "　加成：" + gb);
                if (!it.offhand_wtypes.empty()) {
                    std::string wr;
                    for (auto& w : it.offhand_wtypes) wr += (wr.empty() ? "" : "／") + w;
                    text += "　限主武器：" + wr;
                }
                if (!it.job_req.empty()) {
                    const MapleJobDef* jr = maple_find_job(it.job_req);
                    text += "　限職業：" + (jr ? jr->name : it.job_req);
                }
                text += "\n";
            }
            text += "💰 " + std::to_string(it.price) + " 瘋幣"
                  + (owned > 0 ? "　（持有 " + std::to_string(owned) + "）" : "");
            itembox.add_component_v2(dpp::component()
                .set_type(dpp::cot_section)
                .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text))
                .set_accessory(dpp::component().set_type(dpp::cot_button)
                    .set_label("購買").set_id("maple_eqbuy_" + uid_s + "_" + it.key)
                    .set_style(dpp::cos_success).set_disabled(c.coins < it.price)));
        }
        msg.add_component_v2(itembox);
    }

    dpp::component nav; nav.set_type(dpp::cot_action_row);
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("◀ 上一頁").set_id("maple_eqshop_" + uid_s + "_" + mode + "_" + cat + "_" + std::to_string(page - 1))
        .set_style(dpp::cos_secondary).set_disabled(page <= 0));
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("▶ 下一頁").set_id("maple_eqshop_" + uid_s + "_" + mode + "_" + cat + "_" + std::to_string(page + 1))
        .set_style(dpp::cos_secondary).set_disabled(page >= pages - 1));
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回商店").set_id("maple_shop_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(nav);

    return msg;
}

static dpp::message make_maple_eqbuy_confirm_msg(dpp::snowflake uid, const std::string& item_key) {
    std::string uid_s = std::to_string((uint64_t)uid);
    const MapleItemDef* it = maple_find_item(item_key);
    std::string cat  = it ? maple_cat_of_item(*it) : "earring";
    std::string mode = it ? maple_eqshop_mode_of_item(*it) : "armor";
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    MapleCharacter c = maple_get_or_create(uid);
    int64_t max_afford = 0;
    std::string body;
    if (!it) {
        body = "## ❌ 找不到這件裝備";
    } else {
        max_afford = it->price > 0 ? std::min((int64_t)999, c.coins / it->price) : 0;
        body = "## 🛒 確認購買\n**" + it->name + "**\n";
        if (it->slot == "weapon")
            body += "⚔️ 攻擊力 " + std::to_string(it->atk_bonus)
                  + "　⚡ " + maple_atk_speed_name(it->atk_speed_sec) + "\n";
        body += "單價 **" + std::to_string(it->price) + "** 瘋幣　持有瘋幣：**" + std::to_string(c.coins) + "**\n選擇購買數量：";
    }
    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xF1, 0xC4, 0x0F));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(body));
    msg.add_component_v2(container);

    if (it) {
        // 固定數量的按鈕 id 是 maple_eqbuyok_<uid>_<qty>_<key>（數量放在 key 前面，因為 key 本身含底線）
        static const int64_t QOPTS[] = {1, 5, 10, 50};
        dpp::component qrow; qrow.set_type(dpp::cot_action_row);
        for (int64_t q : QOPTS) {
            qrow.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("×" + std::to_string(q) + "（" + std::to_string(q * it->price) + "）")
                .set_id("maple_eqbuyok_" + uid_s + "_" + std::to_string(q) + "_" + item_key)
                .set_style(dpp::cos_success)
                .set_disabled(q > max_afford));
        }
        msg.add_component_v2(qrow);
    }

    dpp::component row; row.set_type(dpp::cot_action_row);
    if (it) {
        // 「買到上限」用獨立 id、數量伺服器端算，避免剛好等於上面某個固定量時 custom_id 撞號
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label(max_afford > 0 ? "買到上限 ×" + std::to_string(max_afford) : "瘋幣不足")
            .set_id("maple_eqbuymax_" + uid_s + "_" + item_key)
            .set_style(dpp::cos_primary).set_disabled(max_afford <= 0));
    }
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("❌ 取消").set_id("maple_eqshop_" + uid_s + "_" + mode + "_" + cat + "_0").set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

// 「買到上限」二階段確認：先顯示實際數量與總花費再讓玩家確定，避免誤觸一次花光瘋幣
static dpp::message make_maple_eqbuymax_confirm_msg(dpp::snowflake uid, const std::string& item_key) {
    std::string uid_s = std::to_string((uint64_t)uid);
    const MapleItemDef* it = maple_find_item(item_key);
    MapleCharacter c = maple_get_or_create(uid);
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    int64_t max_afford = 0;
    std::string body;
    if (!it) {
        body = "## ❌ 找不到這件裝備";
    } else {
        max_afford = it->price > 0 ? std::min((int64_t)999, c.coins / it->price) : 0;
        int64_t cost = max_afford * it->price;
        body = "## ⚠️ 確認買到上限\n**" + it->name + "** ×" + std::to_string(max_afford)
             + "　共 **" + std::to_string(cost) + "** 瘋幣。確定嗎？";
    }
    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE7, 0x4C, 0x3C));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(body));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    if (it) {
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label(max_afford > 0 ? "✅ 確定購買 ×" + std::to_string(max_afford) : "瘋幣不足")
            .set_id("maple_eqbuymaxok_" + uid_s + "_" + item_key)
            .set_style(dpp::cos_success).set_disabled(max_afford <= 0));
    }
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("❌ 取消").set_id("maple_eqbuy_" + uid_s + "_" + item_key).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    return msg;
}

// ─── 背包 ───────────────────────────────────────────────────────────────────

// 卷軸分類：special＝純白系列（restore_slot）、wpn＝武器卷軸（key 開頭 sc_wpn_）、armor＝其餘（防具/耳環/戒指/項鍊）
static std::string maple_scroll_cat(const MapleScrollDef& s) {
    if (s.restore_slot || s.is_curse_shield) return "special";
    if (s.key.rfind("sc_wpn_", 0) == 0) return "wpn";
    return "armor";
}
// 裝備分類：wpn＝武器、acc＝飾品（耳環/戒指/項鍊）、armor＝其餘（頭盔/手套/套服/鞋子）
static std::string maple_item_cat(const std::string& slot) {
    if (slot == "weapon") return "wpn";
    if (slot == "earring" || slot == "ring" || slot == "necklace") return "acc";
    if (slot == "material") return "etc"; // 雜物／材料（潛能方塊、象徵、咕咕鐘的膠囊等）
    return "armor";
}

// 背包「寶箱」分頁：列出持有的野王寶箱，每個都有開啟按鈕（maple_boxopen_<uid>_<page>_<key>）
static dpp::message make_maple_box_msg(dpp::snowflake uid, int page = 0, const std::string& result = "") {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);

    std::vector<const MapleBoxDef*> owned;
    for (auto& b : MAPLE_BOXES) {
        auto it = c.boxes.find(b.key);
        if (it != c.boxes.end() && it->second > 0) owned.push_back(&b);
    }
    const int PAGE_SIZE = 4;
    int total_pages = std::max(1, (int)((owned.size() + PAGE_SIZE - 1) / PAGE_SIZE));
    page = std::max(0, std::min(page, total_pages - 1));
    int start = page * PAGE_SIZE, end = std::min((int)owned.size(), start + PAGE_SIZE);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE8, 0x7A, 0x41));
    std::string head = "## 🎒 背包\n🪙 瘋幣：**" + std::to_string(c.coins) + "**\n\n**🎁 野王寶箱**\n"
                       "-# 開啟＝打贏一次該首領的掉落（每一項照機率各自判定，可能掉好幾樣也可能沒掉；不含瘋幣、經驗值），掉到的直接放進背包";
    if (!result.empty()) head += "\n\n" + result;
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(head));

    if (owned.empty()) {
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content("（沒有寶箱）"));
    } else {
        for (int i = start; i < end; i++) {
            const MapleBoxDef& b = *owned[i];
            std::string text = "**" + b.name + "**　ID:`" + std::to_string(b.item_id) + "`　×"
                             + std::to_string(c.boxes.at(b.key)) + "\n" + maple_box_contents_text(b);
            container.add_component_v2(dpp::component()
                .set_type(dpp::cot_section)
                .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text))
                .set_accessory(dpp::component().set_type(dpp::cot_button)
                    .set_label("開啟").set_id("maple_boxopen_" + uid_s + "_" + std::to_string(page) + "_" + b.key)
                    .set_style(dpp::cos_success)));
        }
        if (total_pages > 1)
            container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
                .set_content("-# 第 " + std::to_string(page + 1) + "/" + std::to_string(total_pages) + " 頁"));
    }
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("-# 寶箱可用 `!交易` 指令交換（帶上 ID）"));

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    msg.add_component_v2(container);

    dpp::component tabs; tabs.set_type(dpp::cot_action_row);
    tabs.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("📜 卷軸").set_id("maple_bag_" + uid_s + "_scroll").set_style(dpp::cos_secondary));
    tabs.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("📦 其他").set_id("maple_bag_" + uid_s + "_other").set_style(dpp::cos_secondary));
    tabs.add_component(dpp::component().set_type(dpp::cot_button)
        // ID 後面加 _tab：不然會跟第 2 頁的「上一頁」(maple_boxes_<uid>_0) 撞 ID，Discord 會拒收整則訊息
        .set_label("🎁 寶箱").set_id("maple_boxes_" + uid_s + "_0_tab").set_style(dpp::cos_primary).set_disabled(true));
    msg.add_component_v2(tabs);

    if (total_pages > 1) {
        dpp::component pg; pg.set_type(dpp::cot_action_row);
        pg.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("◀ 上一頁").set_id("maple_boxes_" + uid_s + "_" + std::to_string(page - 1))
            .set_style(dpp::cos_secondary).set_disabled(page <= 0));
        pg.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("▶ 下一頁").set_id("maple_boxes_" + uid_s + "_" + std::to_string(page + 1))
            .set_style(dpp::cos_secondary).set_disabled(page >= total_pages - 1));
        msg.add_component_v2(pg);
    }

    dpp::component nav; nav.set_type(dpp::cot_action_row);
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(nav);
    return msg;
}

static dpp::message make_maple_bag_msg(dpp::snowflake uid, const std::string& tab, int page = 0, std::string subcat = "") {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    bool scroll_tab = (tab != "other");

    std::string head = "## 🎒 背包\n🪙 瘋幣：**" + std::to_string(c.coins) + "**";

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE8, 0x7A, 0x41));

    if (scroll_tab) {
        if (subcat != "wpn" && subcat != "armor" && subcat != "special") subcat = "wpn";
        std::string cat_label = subcat == "wpn" ? "武器卷軸" : subcat == "armor" ? "裝備卷軸" : "特殊卷軸";
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content(head + "\n\n**📜 " + cat_label + "**"));

        std::vector<const MapleScrollDef*> owned;
        for (auto& s : MAPLE_SCROLLS) {
            if (maple_scroll_cat(s) != subcat) continue;
            int n = c.scrolls.count(s.key) ? c.scrolls.at(s.key) : 0;
            if (n > 0) owned.push_back(&s);
        }
        const int SCROLL_PAGE_SIZE = 6;
        int total_pages = std::max(1, (int)((owned.size() + SCROLL_PAGE_SIZE - 1) / SCROLL_PAGE_SIZE));
        page = std::max(0, std::min(page, total_pages - 1));
        int start = page * SCROLL_PAGE_SIZE, end = std::min((int)owned.size(), start + SCROLL_PAGE_SIZE);

        if (owned.empty()) {
            container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content("（沒有這個分類的卷軸）"));
        } else {
            for (int i = start; i < end; i++) {
                const MapleScrollDef& s = *owned[i];
                int n = c.scrolls.at(s.key);
                int64_t sell = maple_scroll_sell_price(s);
                std::string text = "**" + s.name + "**　ID:`" + std::to_string(s.item_id) + "`　×" + std::to_string(n) + "\n"
                         + "　適用：" + s.applies_to + "　成功率 " + std::to_string(s.rate) + "%"
                         + (s.explode_pct > 0 ? "（失敗中 " + std::to_string(s.explode_pct) + "% 機率裝備直接爆炸消失）" : "") + "\n"
                         + "　效果：" + maple_scroll_effect_text(s) + "\n"
                         + "　售出單價：🪙" + std::to_string(sell);
                container.add_component_v2(dpp::component()
                    .set_type(dpp::cot_section)
                    .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text))
                    .set_accessory(dpp::component().set_type(dpp::cot_button)
                        .set_label("賣出").set_id("maple_sellconfirm_" + uid_s + "_scroll_" + std::to_string(page) + "_" + subcat + "_" + s.key).set_style(dpp::cos_danger)));
            }
            if (total_pages > 1)
                container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
                    .set_content("-# 第 " + std::to_string(page + 1) + "/" + std::to_string(total_pages) + " 頁"));
        }
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("-# 可用 `!交易` 指令交換（帶上 ID）"));

        dpp::message msg;
        msg.set_flags(dpp::m_using_components_v2);
        msg.add_component_v2(container);

        dpp::component tabs; tabs.set_type(dpp::cot_action_row);
        tabs.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("📜 卷軸").set_id("maple_bag_" + uid_s + "_scroll").set_style(dpp::cos_primary).set_disabled(true));
        tabs.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("📦 其他").set_id("maple_bag_" + uid_s + "_other").set_style(dpp::cos_secondary));
        if (!c.boxes.empty()) // 有寶箱才顯示寶箱分頁
            tabs.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("🎁 寶箱").set_id("maple_boxes_" + uid_s + "_0").set_style(dpp::cos_secondary));
        msg.add_component_v2(tabs);

        dpp::component cats; cats.set_type(dpp::cot_action_row);
        cats.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("武器卷軸").set_id("maple_bagcat_" + uid_s + "_scroll_wpn")
            .set_style(subcat == "wpn" ? dpp::cos_primary : dpp::cos_secondary).set_disabled(subcat == "wpn"));
        cats.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("裝備卷軸").set_id("maple_bagcat_" + uid_s + "_scroll_armor")
            .set_style(subcat == "armor" ? dpp::cos_primary : dpp::cos_secondary).set_disabled(subcat == "armor"));
        cats.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("特殊卷軸").set_id("maple_bagcat_" + uid_s + "_scroll_special")
            .set_style(subcat == "special" ? dpp::cos_primary : dpp::cos_secondary).set_disabled(subcat == "special"));
        msg.add_component_v2(cats);

        if (total_pages > 1) {
            dpp::component pgnav; pgnav.set_type(dpp::cot_action_row);
            pgnav.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("◀ 上一頁").set_id("maple_bagscrollpg_" + uid_s + "_" + std::to_string(page - 1) + "_" + subcat)
                .set_style(dpp::cos_secondary).set_disabled(page <= 0));
            pgnav.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("▶ 下一頁").set_id("maple_bagscrollpg_" + uid_s + "_" + std::to_string(page + 1) + "_" + subcat)
                .set_style(dpp::cos_secondary).set_disabled(page >= total_pages - 1));
            msg.add_component_v2(pgnav);
        }

        dpp::component nav; nav.set_type(dpp::cot_action_row);
        nav.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
        msg.add_component_v2(nav);
        return msg;
    } else {
        if (subcat != "wpn" && subcat != "armor" && subcat != "acc" && subcat != "etc") subcat = "wpn";
        std::string cat_label = subcat == "wpn" ? "武器" : subcat == "armor" ? "裝備" : subcat == "acc" ? "飾品" : "雜物";
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content(head + "\n\n**📦 " + cat_label + "（未穿在身上）**"));

        // 先收集全部項目再分頁顯示，避免裝備/強化實例太多時一次塞爆 Discord 訊息的元件上限（背包打不開）
        // sell_id 要等分頁 page 確定(clamp後)才能組，不然跟實際顯示的頁碼會對不上
        struct BagEntry { std::string text, kind, ref; bool can_sell; bool is_book = false; };
        std::vector<BagEntry> entries;
        for (auto& [k, n] : c.equipment) {
            if (n <= 0) continue;
            const MapleItemDef* it = maple_find_item(k);
            if (!it || maple_item_cat(it->slot) != subcat) continue;
            bool is_book = !maple_skill_book_item_target(k).first.empty();
            bool is_offhand = !maple_item_shop_sellable(*it); // 副武器／潛能方塊不能賣給遊戲換瘋幣，只能 !交易，但仍要顯示在這裡
            int64_t sell = maple_item_sell_price(*it);
            std::string text = "**" + it->name + "**　ID:`" + std::to_string(it->item_id) + "`　×" + std::to_string(n);
            if (!it->desc.empty()) text += "\n-# " + it->desc;
            if (is_book) text += "\n　可以在這裡直接使用，解鎖對應技能";
            else text += is_offhand ? "\n　只能用 `!交易`／`/交易` 交換，或到特殊商店換潛能方塊" : ("\n　售出單價：🪙" + std::to_string(sell));
            entries.push_back({text, "item", k, !is_offhand && !is_book, is_book});
        }
        for (auto& e : c.enh_items) {
            if (maple_enh_is_equipped(c, e.id)) continue;
            const MapleItemDef* it = maple_find_item(e.base_key);
            if (!it || maple_item_cat(it->slot) != subcat) continue;
            bool is_offhand = (it->slot == "offhand");
            int64_t sell = maple_item_sell_price(*it) + maple_enh_extra_sell_value(e);
            std::string text = "**" + it->name + "**" + maple_enh_badge(e, it->slot)
                              + "　ID:`" + std::to_string(mv_enh_trade_id(e.id)) + "`";
            if (maple_enh_has_bonus(e)) text += "（" + maple_enh_bonus_text(e) + "）";
            text += is_offhand ? "\n　只能用 `!交易`／`/交易` 交換" : ("\n　售出單價：🪙" + std::to_string(sell));
            entries.push_back({text, "enh", std::to_string(e.id), !is_offhand});
        }

        // 每頁 6 件：8 件時（3元件/件）＋分頁列＋寶箱分頁＋4個分類按鈕會到 42 個元件，超過 Discord 上限 40，整頁送不出去
        const int PAGE_SIZE = 6;
        int total_pages = std::max(1, (int)((entries.size() + PAGE_SIZE - 1) / PAGE_SIZE));
        page = std::max(0, std::min(page, total_pages - 1));
        int start = page * PAGE_SIZE, end = std::min((int)entries.size(), start + PAGE_SIZE);

        if (entries.empty()) {
            container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content("（沒有這個分類的備用裝備）"));
        } else {
            for (int i = start; i < end; i++) {
                if (entries[i].is_book) {
                    std::string use_id = "maple_bookuse_" + uid_s + "_" + entries[i].ref;
                    container.add_component_v2(dpp::component()
                        .set_type(dpp::cot_section)
                        .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(entries[i].text))
                        .set_accessory(dpp::component().set_type(dpp::cot_button)
                            .set_label("使用").set_id(use_id).set_style(dpp::cos_success)));
                    continue;
                }
                std::string sell_id = "maple_sellconfirm_" + uid_s + "_" + entries[i].kind + "_"
                                     + std::to_string(page) + "_" + subcat + "_" + entries[i].ref;
                container.add_component_v2(dpp::component()
                    .set_type(dpp::cot_section)
                    .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(entries[i].text))
                    .set_accessory(dpp::component().set_type(dpp::cot_button)
                        .set_label(entries[i].can_sell ? "賣出" : "🚫 只能交易").set_id(sell_id)
                        .set_style(dpp::cos_danger).set_disabled(!entries[i].can_sell)));
            }
            if (total_pages > 1)
                container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
                    .set_content("-# 第 " + std::to_string(page + 1) + "/" + std::to_string(total_pages) + " 頁"));
        }
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("-# 純裝備／強化裝備都可以用 `!交易`／`/交易` 交換（帶上 ID）"));

        dpp::message msg;
        msg.set_flags(dpp::m_using_components_v2);
        msg.add_component_v2(container);

        dpp::component tabs; tabs.set_type(dpp::cot_action_row);
        tabs.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("📜 卷軸").set_id("maple_bag_" + uid_s + "_scroll")
            .set_style(dpp::cos_secondary));
        tabs.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("📦 其他").set_id("maple_bag_" + uid_s + "_other")
            .set_style(dpp::cos_primary).set_disabled(true));
        if (!c.boxes.empty()) // 有寶箱才顯示寶箱分頁
            tabs.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("🎁 寶箱").set_id("maple_boxes_" + uid_s + "_0").set_style(dpp::cos_secondary));
        msg.add_component_v2(tabs);

        dpp::component cats; cats.set_type(dpp::cot_action_row);
        cats.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("武器").set_id("maple_bagcat_" + uid_s + "_other_wpn")
            .set_style(subcat == "wpn" ? dpp::cos_primary : dpp::cos_secondary).set_disabled(subcat == "wpn"));
        cats.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("裝備").set_id("maple_bagcat_" + uid_s + "_other_armor")
            .set_style(subcat == "armor" ? dpp::cos_primary : dpp::cos_secondary).set_disabled(subcat == "armor"));
        cats.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("飾品").set_id("maple_bagcat_" + uid_s + "_other_acc")
            .set_style(subcat == "acc" ? dpp::cos_primary : dpp::cos_secondary).set_disabled(subcat == "acc"));
        cats.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("雜物").set_id("maple_bagcat_" + uid_s + "_other_etc")
            .set_style(subcat == "etc" ? dpp::cos_primary : dpp::cos_secondary).set_disabled(subcat == "etc"));
        msg.add_component_v2(cats);

        if (total_pages > 1) {
            dpp::component pg; pg.set_type(dpp::cot_action_row);
            pg.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("◀ 上一頁").set_id("maple_bagpg_" + uid_s + "_" + std::to_string(page - 1) + "_" + subcat)
                .set_style(dpp::cos_secondary).set_disabled(page <= 0));
            pg.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("▶ 下一頁").set_id("maple_bagpg_" + uid_s + "_" + std::to_string(page + 1) + "_" + subcat)
                .set_style(dpp::cos_secondary).set_disabled(page >= total_pages - 1));
            msg.add_component_v2(pg);
        }

        dpp::component nav; nav.set_type(dpp::cot_action_row);
        nav.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("↩ 返回").set_id("maple_home_" + uid_s).set_style(dpp::cos_secondary));
        msg.add_component_v2(nav);
        return msg;
    }
}

// 實際執行賣出（item／scroll 可堆疊賣 qty 個；enh 固定賣 1 個，qty 參數忽略）。
// 回傳換得的瘋幣（err 非空時一定是 0）；呼叫前必須持有 data_mutex。
static int64_t maple_sell_execute_locked(MapleCharacter& c, const std::string& kind, const std::string& ref,
                                         int64_t qty, std::string& err, std::string& scroll_subcat) {
    if (kind == "enh") {
        int eid = 0; try { eid = std::stoi(ref); } catch (...) {}
        auto eit = std::find_if(c.enh_items.begin(), c.enh_items.end(),
                                [&](const MapleEnhItem& e){ return e.id == eid; });
        if (eit == c.enh_items.end() || maple_enh_is_equipped(c, eid)) {
            err = "找不到這件裝備，可能已經賣掉或穿上了。"; return 0;
        }
        const MapleItemDef* it = maple_find_item(eit->base_key);
        if (!it) { err = "資料異常，找不到裝備定義。"; return 0; }
        if (it->slot == "offhand") { err = "副武器不能賣給遊戲換瘋幣，只能用 !交易 跟其他玩家交換。"; return 0; }
        int64_t gained = maple_item_sell_price(*it) + maple_enh_extra_sell_value(*eit);
        c.coins += gained;
        c.enh_items.erase(eit);
        return gained;
    }
    if (kind == "scroll") {
        const MapleScrollDef* s = maple_find_scroll(ref);
        auto qit = c.scrolls.find(ref);
        if (!s || qit == c.scrolls.end() || qit->second <= 0) {
            err = "找不到這個卷軸，可能已經賣掉或用掉了。"; return 0;
        }
        scroll_subcat = maple_scroll_cat(*s);
        if (qty > qit->second) qty = qit->second;
        if (qty <= 0) { err = "數量不對。"; return 0; }
        int64_t gained = maple_scroll_sell_price(*s) * qty;
        c.coins += gained;
        qit->second -= (int)qty;
        if (qit->second <= 0) c.scrolls.erase(qit);
        return gained;
    }
    auto qit = c.equipment.find(ref);
    const MapleItemDef* it = maple_find_item(ref);
    if (qit == c.equipment.end() || qit->second <= 0 || !it) {
        err = "找不到這件裝備，可能已經賣掉或穿上了。"; return 0;
    }
    if (!maple_item_shop_sellable(*it)) {
        err = it->name + " 不能賣給遊戲換瘋幣，只能用 !交易 跟其他玩家交換。"; return 0;
    }
    if (qty > qit->second) qty = qit->second;
    if (qty <= 0) { err = "數量不對。"; return 0; }
    int64_t gained = maple_item_sell_price(*it) * qty;
    c.coins += gained;
    qit->second -= (int)qty;
    if (qit->second <= 0) c.equipment.erase(qit);
    return gained;
}

// kind=="item"：ref 是道具 key（賣一個純裝備）；kind=="enh"：ref 是強化實例 id（賣掉那一件，整個消失）；kind=="scroll"：ref 是卷軸 key（賣一個）
// item／scroll 會堆疊，n>1 時顯示數量選擇（×1/5/10/全部賣出）；enh 每個都是獨立實例，不堆疊，維持單件確認。
// page/subcat：賣出前所在的背包頁碼／分類，賣出或取消後要原頁返回，不能跳回第一頁（見 maple_bagpg_／maple_bagscrollpg_）
static dpp::message make_maple_sell_confirm_msg(dpp::snowflake uid, const std::string& kind, int page, const std::string& subcat, const std::string& ref) {
    MapleCharacter c = maple_get_or_create(uid);
    std::string uid_s = std::to_string((uint64_t)uid);
    std::string name; int64_t price = 0; bool found = false; int64_t n = 1;
    std::string page_s = std::to_string(page);
    std::string back_id = (kind == "scroll")
        ? ("maple_bagscrollpg_" + uid_s + "_" + page_s + "_" + subcat)
        : ("maple_bagpg_" + uid_s + "_" + page_s + "_" + subcat);

    if (kind == "enh") {
        int eid = 0; try { eid = std::stoi(ref); } catch (...) {}
        for (auto& e : c.enh_items) {
            if (e.id != eid || maple_enh_is_equipped(c, e.id)) continue;
            const MapleItemDef* it = maple_find_item(e.base_key);
            if (!it || it->slot == "offhand") break; // 副武器不能賣給遊戲換瘋幣
            name = it->name + maple_enh_badge(e, it->slot);
            price = maple_item_sell_price(*it) + maple_enh_extra_sell_value(e);
            found = true;
            break;
        }
    } else if (kind == "scroll") {
        const MapleScrollDef* s = maple_find_scroll(ref);
        n = c.scrolls.count(ref) ? c.scrolls.at(ref) : 0;
        if (s && n > 0) { name = s->name; price = maple_scroll_sell_price(*s); found = true; }
    } else {
        n = c.equipment.count(ref) ? c.equipment.at(ref) : 0;
        const MapleItemDef* it = maple_find_item(ref);
        if (it && n > 0 && maple_item_shop_sellable(*it)) { name = it->name; price = maple_item_sell_price(*it); found = true; }
    }

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE7, 0x4C, 0x3C));
    if (!found) {
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content("## ❌ 找不到這個物品\n可能已經賣掉或用掉了。"));
        msg.add_component_v2(container);
        dpp::component row; row.set_type(dpp::cot_action_row);
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("↩ 返回背包").set_id(back_id).set_style(dpp::cos_secondary));
        msg.add_component_v2(row);
        return msg;
    }

    bool stackable = (kind != "enh") && n > 1;
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## ⚠️ 確認賣出\n**" + name + "**" + (stackable ? "　持有 ×" + std::to_string(n) : "")
                    + "\n單價 🪙**" + std::to_string(price) + "** 瘋幣，賣出後直接消失。"
                    + (stackable ? "選擇賣出數量：" : "確定嗎？")));
    msg.add_component_v2(container);

    if (stackable) {
        static const int64_t QOPTS[] = {1, 5, 10, 50};
        dpp::component qrow; qrow.set_type(dpp::cot_action_row);
        for (int64_t q : QOPTS) {
            if (q > n) continue;
            qrow.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("×" + std::to_string(q) + "（+" + std::to_string(q * price) + "）")
                .set_id("maple_sellqty_" + uid_s + "_" + kind + "_" + page_s + "_" + subcat + "_" + std::to_string(q) + "_" + ref)
                .set_style(dpp::cos_danger));
        }
        msg.add_component_v2(qrow);

        dpp::component row; row.set_type(dpp::cot_action_row);
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("💰 全部賣出 ×" + std::to_string(n) + "（+" + std::to_string(n * price) + "）")
            .set_id("maple_sellmax_" + uid_s + "_" + kind + "_" + page_s + "_" + subcat + "_" + ref).set_style(dpp::cos_danger));
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("❌ 取消").set_id(back_id).set_style(dpp::cos_secondary));
        msg.add_component_v2(row);
        return msg;
    }

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("✅ 確定賣出（+" + std::to_string(price) + " 瘋幣）")
        .set_id("maple_sellok_" + uid_s + "_" + kind + "_" + page_s + "_" + subcat + "_" + ref).set_style(dpp::cos_danger));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("❌ 取消").set_id(back_id).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

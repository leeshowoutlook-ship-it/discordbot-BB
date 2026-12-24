#pragma once
#include <dpp/dpp.h>
#include "commafy.h"
#include <string>
#include <vector>
#include <map>
#include <set>
#include <mutex>
#include <atomic>
#include <tuple>
#include <cmath>
#include <fstream>
#include <sstream>

// ─── Structs ──────────────────────────────────────────────────────────────────

struct Config {
    std::string token;
    std::string notify_user_id;
    std::string img_normal;
    std::string img_hard;
    std::string img_flame;
    std::string min_bet_thread_id;  // thread that enforces 5000 minimum bet
    std::string allin_thread_id;    // thread that enforces ALLIN (full balance, min 20000)
    std::string allin_500k_thread_id; // 不能玩遊戲的討論串
    std::string claim_blocked_thread_id; // 這個討論串禁止 !領取／/領取，誤用會自動警告
    std::string lottery_thread2_id; // 另一個不能玩遊戲的討論串
};

struct ActiveMsg {
    dpp::snowflake msg_id;
    dpp::snowflake channel_id;
};

struct Giveaway {
    uint64_t       id;
    dpp::snowflake channel_id;
    dpp::snowflake msg_id;
    dpp::snowflake host_id;
    std::string    prize;
    int            winner_count = 1;
    std::string    provider;          // optional mention string, e.g. "<@123>"
    std::string    mention;           // optional extra ping
    std::string    note;              // optional
    dpp::snowflake role_restriction;  // 0 = no restriction
    std::string    role_name;         // display name for role_restriction
    time_t         end_time = 0;
    int64_t        entry_cost = 0;  // chips required to join (0 = free)
    std::set<dpp::snowflake> participants;
    bool           ended = false;
};


// ─── Chip system ──────────────────────────────────────────────────────────────

struct ChipData {
    int64_t chips              = 0;
    time_t  last_claim         = 0;
    time_t  last_weekly        = 0;
    time_t  last_hunt_daily    = 0;
    time_t  last_weekly_scroll = 0;
    time_t  vip_until          = 0; // 尊爵VIP 到期時間
    time_t  vip_last_claim     = 0; // VIP 上次自動領取時間（獨立於手動領取）
    time_t  supervisor_until   = 0; // 寵物監工 到期時間
    time_t  insurance_until    = 0; // 醫療保險 到期時間
    int     free_xfer          = 0; // 免手續費轉帳次數
    time_t  risk_dice_day      = 0; // 园园的風險骰子：上次使用的時間（用來判斷是否跨天）
    int     risk_dice_uses     = 0; // 當天已使用次數（上限 2，跨天重置）
    int     claim_fail_streak  = 0; // 領取驗證連續答錯/逾時次數，每次領取成功歸零，用來延長鎖定時間
    int     claim_fail_total   = 0; // 累積總答錯/逾時次數，不會歸零
};

// ─── !領取 防腳本按鈕驗證 ───────────────────────────────────────────────────────
// 每次手動領取都有 CLAIM_VERIFY_CHANCE% 機率要求按鈕驗證才會真正發放
// （不限連續整點，避免靠跳過整點規避），提高固定排程腳本的模擬成本。用 data_mutex 保護。
struct ClaimChallenge {
    int                      correct_idx = 0;
    std::vector<std::string> options;    // 按鈕上顯示的文字（表情符號或數字答案）
    std::string              prompt;     // 驗證題目描述
    time_t                   expires_at  = 0;
    uint64_t                 token       = 0;  // 讓逾時計時器只處理自己那一次挑戰，不會誤傷後來新出的題目
    dpp::snowflake           channel_id;       // 逾時後要編輯提示訊息用（!領取，一般頻道訊息）
    dpp::snowflake           message_id;
    std::string              interaction_token; // 逾時後要編輯提示訊息用（/領取，ephemeral 只能靠這個編輯）
};
inline std::map<dpp::snowflake, ClaimChallenge> claim_challenges;
inline std::atomic<uint64_t> claim_challenge_token_seq{1};
static const int CLAIM_VERIFY_CHANCE   = 20; // 每次手動領取觸發驗證的機率（%）——不看是否連續整點，避免被規避
static const int CLAIM_VERIFY_SECS     = 60; // 驗證時限（秒）：逾時未按也會被鎖
static const int CLAIM_PENALTY_HOURS   = 2;  // 答錯／逾時：基礎鎖定時數，會依連續失敗次數累加
static const int CLAIM_PENALTY_MAX_HRS = 24; // 鎖定時數上限
inline bool g_claim_verify_enabled = true;   // 全局開關：false = 所有人領取跳過驗證
inline bool g_owner_raid_auto = false;        // 管理員面板「123」：擁有者自己的突襲自動簽到＋其他機制私訊提醒

struct BankData {
    int64_t deposited         = 0;
    int64_t deposit_time      = 0;  // legacy, kept for JSON compat
    int64_t loan              = 0;
    int64_t loan_time         = 0;
    int64_t daily_min         = 0;  // 當天最低存款（計息基礎）
    int64_t last_interest_day = 0;  // 上次計息的 UTC+8 day number
};

struct PendingTransfer {
    dpp::snowflake from_uid, to_uid;
    int64_t        amount;
    std::string    from_name, to_name;
    time_t         created_at;
};

// ─── Blackjack stats ──────────────────────────────────────────────────────────

struct BJStats {
    int     wins   = 0;
    int     losses = 0;
    int     pushes = 0;
    int64_t profit = 0;
};

// ─── Dice stats ───────────────────────────────────────────────────────────────

struct DiceStats {
    int     wins   = 0;
    int     losses = 0;
    int64_t profit = 0;
};

struct EuRouletteStats {
    int     wins   = 0;
    int     losses = 0;
    int64_t profit = 0;
};

// ─── Shop purchase record ─────────────────────────────────────────────────────

struct PurchaseRecord {
    uint64_t       id;
    dpp::snowflake uid;
    std::string    username;
    std::string    item_name;
    int64_t        price;
    time_t         timestamp;
    std::string    source;   // "maple" | "virtual"
};

// ─── Virtual pet ─────────────────────────────────────────────────────────────

struct Pet {
    std::string chain;        // "嫩寶" | "菇菇仔" | "肥肥" | "小企鵝"
    int         stage  = 0;   // 0=egg, 1, 2, 3
    int         exp    = 0;
    int         work_task = 0; // 0=none, 1=1hr, 4=4hr, 8=8hr
    time_t      work_end  = 0;
    std::string variant   = ""; // "" | "苔蘚" | "殭屍" | "藍菇" | "沙漠" | "企鵝王"
    std::string custom_name = "";
    std::string talent    = ""; // 天賦一，見 ALL_TALENTS（pet.h）
    std::string talent2   = ""; // 天賦二，需先用「第二天賦解鎖石」解鎖才能賦予；不可跟天賦一相同
    bool        talent2_unlocked = false; // 是否已使用第二天賦解鎖石
    std::vector<std::string> statuses; // "受傷"|"憂鬱"|"肌肉緊繃"|"疲勞"
    time_t      onsen_end  = 0;      // 泡溫泉到期時間 (0 = 未在泡溫泉)
    bool        is_supervisor_work = false; // 由監工自動派出的打工，收益×0.6
    bool        notify_after_work  = false; // 打工/溫泉完成後私訊通知
    bool        work_notified      = false; // 打工：已發送通知（防重複）
    bool        onsen_notified     = false; // 溫泉：已發送通知（防重複）
    bool        onsen_pending_reward = false; // 溫泉已到期結算（狀態已清除），但還沒在寵物頁面顯示過結果/抽過黃金釣竿獎勵
    int         enh_atk = 0; // 強化等級 0~10：攻擊力每層 +1%
    int         enh_def = 0; // 強化等級 0~10：防禦力每兩層 +1
    int         enh_hp  = 0; // 強化等級 0~10：生命值每層 +1%
    int         bonus_hp = 0; // 華瑄的變身密藥：每喝一瓶永久 +1（消耗品，全球限量100瓶）
};

// ─── Equipment ────────────────────────────────────────────────────────────────

struct PlayerEquipment {
    std::string weapon;   // GachaItem key or ""
    std::string glove;
    std::string clothes;
    std::string shoes;
    std::string orb;
    std::string ring;     // 戒指：獨立欄位，不計入套裝計數（比照 orb）
};

// ─── Village game ─────────────────────────────────────────────────────────────

struct VillageSpirit {
    std::string name;
    int hp;
    int max_hp;
    int atk;
    int def;
};

struct VillageGame {
    std::string    inari_note;     // 稻荷神加成說明（結算畫面顯示用）
    dpp::snowflake uid;
    dpp::snowflake channel_id;
    dpp::snowflake msg_id  = 0;
    std::string    group_key;
    std::vector<VillageSpirit> spirits;
    int  pet_hp     = 0;
    int  pet_max_hp = 0;
    int  pet_atk    = 0;
    int  pet_def    = 0;
    int  pet_crit   = 0; // 江湖套裝：爆擊率%
    int  pet_hermes_atk_pct = 100; int pet_hermes_double_pct = 0; int pet_hermes_crit_dmg_pct = 0; // 赫耳墨斯套裝
    int  turn           = 1;
    int  selected_target = -1;
    time_t started_at = 0;
    dpp::timer timer_id = 0;
    std::string log_line;
    std::string orb_key;
    std::string ring_key;
    bool        latus_orb_triggered = false;
    int         bear_block_turns = 0;
    bool        underwear_first_atk_used = false; // 觀觀遺失的胖次：本場首次攻擊 +5 ATK 是否已用掉
    int         lifegoddess_uses = 0; // 生命女神的寶珠：單人回血已使用次數（上限3或4，真名版）
    int         bear_block_pct = 60; // 巨山狂熊觸發時的減傷%（真名熊王貝奧武夫為75）
    bool        player_first = true; // 迅捷狼王／狼王加爾姆：是否本場先手
};

// ─── Adventure ────────────────────────────────────────────────────────────────

struct AdventureSetup {
    std::string    region_key;
    int            duration_hours  = 0;
    int64_t        funds           = -1;  // -1 = not set
    int            partner         = -1;  // -1 = unset, 0 = no pet, 1 = with pet
    bool           notify_on_finish = false;
    bool           star_boost       = false; // 投入星星：收取時防空包彈 + 探索度+10
    dpp::snowflake setup_msg_id    = 0;   // for modal response to edit original setup page
    dpp::snowflake setup_ch_id     = 0;
};

struct AdventureGame {
    dpp::snowflake uid;
    dpp::snowflake ch        = 0;  // 出發頻道，DM 失敗時用來 fallback 通知
    std::string region_key;
    int     duration_hours = 0;
    int64_t funds          = 0;
    bool    pet_along      = false;
    int     pet_stage      = 0;
    std::string pet_talent1, pet_talent2;
    time_t  start_time     = 0;
    time_t  end_time       = 0;
    bool    notify_on_finish = false;
    bool    finish_notified  = false;
    bool    star_boost       = false;
    bool    no_interest      = false; // 出發時寵物是否有「毫無興致」狀態：探索度 -15（整趟固定，中途治好也不變）
};

// ─── Monster hunt active game ─────────────────────────────────────────────────

struct MonsterHuntGame {
    std::string    inari_note;     // 稻荷神加成說明（結算畫面顯示用）
    dpp::snowflake uid;
    dpp::snowflake channel_id;
    dpp::snowflake msg_id      = 0;
    std::string    difficulty;     // "easy"/"normal"/"hard"/"king"
    std::string    monster_key;
    std::string    monster_name;
    int            monster_hp     = 0;
    int            monster_max_hp = 0;
    int            monster_atk    = 0;
    int            monster_def    = 0;
    int            pet_hp         = 0;
    int            pet_max_hp     = 0;
    int            pet_atk        = 0;
    int            pet_def        = 0;
    int            pet_crit       = 0; // 江湖套裝：爆擊率%
    int            pet_hermes_atk_pct = 100; int pet_hermes_double_pct = 0; int pet_hermes_crit_dmg_pct = 0; // 赫耳墨斯套裝
    bool           player_first   = true;
    int            turn            = 1;
    time_t         started_at     = 0;
    dpp::timer     timer_id       = 0;
    std::string    log_line;
    std::string    orb_key;
    std::string    ring_key;
    bool           battlecry_pending = false;
    int            atk_down_turns    = 0;  // 巨山狂熊觸發時剩餘的怪物ATK削弱回合數
    int            atk_down_pct      = 60; // 巨山狂熊觸發時的削弱%（真名熊王貝奧武夫為75）
    int            poison_turns      = 0;  // 大蛇丸靈魂寶珠：劇毒debuff剩餘回合數（重新命中會直接覆蓋成5，不疊加）
    int            poison_dmg        = 0;  // 劇毒debuff每回合傷害（命中當下攻擊力的10%）
    bool           latus_orb_triggered = false;
    bool           underwear_first_atk_used = false; // 觀觀遺失的胖次：本場首次攻擊 +5 ATK 是否已用掉
    int            lifegoddess_uses = 0; // 生命女神的寶珠：單人回血已使用次數（上限3）
};

// ─── 楓之谷世界（養成系統）────────────────────────────────────────────────────

// 已強化的裝備實例（未強化的裝備仍以 MapleCharacter::equipment 計數保存）
struct MapleEnhItem {
    int         id = 0;             // 角色內唯一序號
    std::string base_key;           // 對應 MapleItemDef.key
    int         add_primary   = 0;  // 卷軸累積的主屬性
    int         add_secondary = 0;  // 卷軸累積的副屬性
    int         add_atk       = 0;  // 卷軸累積的攻擊力
    int         add_str = 0, add_dex = 0, add_int = 0, add_luk = 0; // 卷軸累積的「全屬性」（不分職業，四維各自加）
    int         enh_count     = 0;  // 已成功強化次數（顯示用）
    int         slots_used    = 0;  // 已使用的卷軸次數（成功或失敗都算；武器上限7、其餘5）
    bool        curse_shield  = false; // 詛咒保護卷套用中：下一次本該爆炸的強化結果會被擋下來，用掉後失效
    // 潛能（目前只開放副武器）：0=普通/1=稀有/2=史詩/3=傳說，決定重骰時每行詞條的品質分布。
    // 三行各自：type（見 MAPLE_POT_* 常數，-1=還沒洗過）、value（骰出的數值）、
    // sub（type 是「隨機屬性」系列時：0=力量/1=敏捷/2=智力/3=幸運，其餘type不使用）、locked（鎖定時重骰會跳過這行）。
    int  pot_grade = 0;
    int  pot1_type = -1; double pot1_value = 0; int pot1_sub = 0; bool pot1_locked = false;
    int  pot2_type = -1; double pot2_value = 0; int pot2_sub = 0; bool pot2_locked = false;
    int  pot3_type = -1; double pot3_value = 0; int pot3_sub = 0; bool pot3_locked = false;
};

// 陣營系統：全服共用一份等級/經驗（不分玩家），加入/退出不影響陣營本身的進度。
// 陣營每升一級獲得1點「陣營技能點」，由該陣營的統帥（得票最多的成員）自由分配到三種增益上（只在冒險中生效）。
struct MapleFactionState {
    int level = 0; int64_t exp = 0;
    int atk_pts = 0;  // 分配到「攻擊力」的點數，每點 +1 武器攻擊力（只在冒險生效）
    int exp_pts = 0;  // 分配到「經驗加成」的點數，每點 +1%
    int coin_pts = 0; // 分配到「瘋幣加成」的點數，每點 +1%
};
inline std::map<std::string, MapleFactionState> maple_faction_state;

struct MapleCharacter {
    dpp::snowflake uid;
    int            level  = 1;
    int64_t        exp    = 0;
    int64_t        coins  = 0;   // 瘋幣，楓之谷世界專屬貨幣
    int            def    = 5;
    int            max_hp = 50;
    // 能力值：基礎各4點，每升一級可自由分配5點
    int            str_stat = 4;
    int            dex_stat = 4;
    int            int_stat = 4;
    int            luk_stat = 4;
    bool           ap_reset_used = false; // 重新配點限一次
    std::string    job = "beginner";      // beginner/warrior/mage/thief/archer/pirate/二轉職業key
    // 裝備欄位（攻擊力來自武器等裝備加總，未裝備武器時為0）
    std::string    eq_weapon  = "wooden_sword"; // 預設裝備新手木劍
    std::string    eq_offhand;  // 副武器（飛鏢/雙刀/魔導書/聖典/瞄準鏡/盾牌），依主武器類型（部分再加職業）限定，空＝沒裝備
    std::string    eq_earring;
    std::string    eq_helmet;
    std::string    eq_glove;
    std::string    eq_clothes;
    std::string    eq_shoes;
    std::string    eq_ring;
    std::string    eq_ring2;    // 第二格戒指（跟 eq_ring 一樣只能裝 slot=="ring" 的道具）
    std::string    eq_necklace;
    double         weapon_mastery = 0.10; // 熟練度，預設10%，攻擊力下限公式用
    std::map<std::string,int> skill_levels; // 技能key -> 已投入等級
    bool           skill_reset_used = false; // 技能點數重製限一次（免費）
    std::map<std::string,int> scrolls;      // 卷軸key -> 持有數量
    std::map<std::string,int> equipment;    // 未強化裝備key -> 持有數量（不含已穿在身上的預設新手木劍）
    std::map<std::string,int> boxes;        // 野王寶箱key -> 持有數量（開啟後從該首領掉落表抽一次）
    std::vector<MapleEnhItem> enh_items;    // 已強化的裝備實例（含已穿在身上的，用 eq_* 的 "#id" 參照）
    int            enh_next_id = 1;         // 下一個強化實例序號
    std::string    adv_atk_skill;   // 冒險／戰鬥計算使用的攻擊技能key，空字串＝普通攻擊
    std::string    adv_region;      // 目前冒險中的區域key，空字串＝沒有在冒險
    time_t         adv_started_at = 0;
    int            adv_last_bracket = -1;  // 上次瀏覽的冒險等級區間頁籤，-1＝從未選過
    std::string    wb_region;         // 目前挑戰中的野外首領區域key，空字串＝沒有在挑戰
    time_t         wb_started_at    = 0;
    int64_t        wb_required_secs = 0; // 出發當下鎖定的預計擊殺秒數（不顯示給玩家，只用來判定何時結算）
    int64_t        wb_epoch         = 0; // 出發當下的 dead_since 快照，結算時若全服狀態已變動（被別人搶先）就視為無功而返
    time_t         nm_explore_until = 0; // 夜市徒步區探索中，到這個時間點(epoch)才能查看結果；0＝沒有在探索
    std::string    nm_explore_region;    // 探索完要查看的頻道key（night_market7／night_market7_1）
    int64_t        monsters_defeated = 0;
    int64_t        token_week_id    = 0;   // 代幣商店：上次兌換所屬的週次（epoch 週）
    int64_t        token_week_spent = 0;   // 代幣商店：本週已用掉的籌碼數
    std::string    raid_room_id;    // 目前所在的突襲首領房間ID，空字串＝沒有在房間裡
    int64_t        raid_week_id    = 0; // 突襲首領：上次計算所屬的週次（epoch週，跟代幣商店同一套）
    int            raid_week_used  = 0; // 本週已經完成結算的突襲次數
    int            raid_week_extra = 0; // 本週從特殊商店買到的額外次數（每次+1，一週最多買4次）
    std::map<std::string,int> raid_clears; // 突襲首領 key -> 累計成功結算次數
    std::string    faction_key;         // 目前所屬陣營，空字串＝沒有加入任何陣營
    int64_t        faction_donate_week_id   = 0; // 陣營捐贈：上次捐贈所屬的週次（epoch週，跟代幣商店同一套）
    int            faction_donate_week_used = 0; // 本週已捐贈次數（上限1次／2000瘋幣）
    dpp::snowflake faction_vote_for = 0;    // 陣營統帥投票：投給的成員uid，0＝還沒投票
    time_t         created_at = 0;
    std::string    companion_buff;     // 假人夥伴目前「使用中」的buff key，空字串＝沒有使用
    std::map<std::string, time_t> companion_owned; // 已購買的假人buff key -> 到期時間；每個buff各自購買、各自計時7天，期限內可以隨意切換使用
    int            job4_stage = 0;       // 四轉任務進度：0＝第一階段；1＝第二階段；2＝第三階段（付女神使徒五百萬）；3＝第四階段（上交方塊濃縮液）；4＝第四階段已完成
    std::string    job4_medium;          // 四轉任務第二階段上交的媒介道具key（神偷可選不同媒介，會決定轉職結果）
    int            bonus_sp = 0;         // 完成四轉任務獎勵的額外技能點數（+5，不算在等級常規點數裡）
    int            bonus_ap = 0;         // 完成四轉任務獎勵的額外能力值點數（+5，不算在等級常規點數裡）
    std::string    knight4_enchant_choice; // 騎士線附魔選擇："knight_enchant_fire"(火)／"knight_enchant_ice"(冰)／"knight_enchant_lightning"(雷)／"knight4_holy_enchant"(聖)／空字串(不使用)，同時只有一個生效
    // 技能書解鎖：key＝技能key，value＝目前解鎖到的上限等級（0或沒有這個key＝完全沒解鎖，不能投點）。
    // 消耗母書解鎖到 min(10,該技能滿級)；之後要再更高（目前只有女神祝福15/20）要另外用高階技能書，有成功率。
    std::map<std::string,int> skill_book_cap;
};

// ─── Raid system ─────────────────────────────────────────────────────────────

struct RaidPlayer {
    dpp::snowflake uid;
    std::string    display_name;
    std::string    avatar_url;
    int            hp         = 0;
    int            max_hp     = 0;
    int            atk        = 0;
    int            def        = 0;
    int            crit_pct   = 0; // 江湖套裝：爆擊率%
    int            hermes_atk_pct = 100; int hermes_double_pct = 0; int hermes_crit_dmg_pct = 0; // 赫耳墨斯套裝
    std::string    orb_key;          // equipped orb
    std::string    ring_key;         // equipped ring
    bool           clock_ring_used = false; // 鐘錶戒：本場是否已觸發過（每場限1次）
    bool           alive          = true;
    int            stunned_turns  = 0;     // turns remaining stunned (boss skill)
    bool           power_skip     = false; // skip next turn after using 強攻
    bool           speed_extra_used = false; // 迅捷：already got extra turn this round
    bool           battlecry_next = false; // next attack +25% (from 戰吼 targeting)
    bool           latus_orb_triggered = false;
    bool           underwear_first_atk_used = false; // 觀觀遺失的胖次：本場首次攻擊 +5 ATK 是否已用掉
};

struct RaidRoom {
    dpp::snowflake         channel_id;
    dpp::snowflake         host_uid;
    dpp::snowflake         msg_id   = 0;
    std::string            boss_key = "latus";
    std::vector<dpp::snowflake>     member_uids;
    std::map<dpp::snowflake, std::string> member_names;
    std::map<dpp::snowflake, std::string> member_avatars;
    time_t                 created_at = 0;
    bool                   practice_mode = false;
    dpp::timer             timer_id   = 0; // 10 分鐘逾時計時器；房間提早解散/開戰時要記得停掉，
                                            // 不然頻道換了新房間後，舊計時器到期還是會誤殺新房間
};

struct RaidGame {
    dpp::snowflake              channel_id;
    dpp::snowflake              msg_id         = 0;
    dpp::snowflake              host_uid       = 0; // 開房者：唯一能按「放棄討伐」的人
    std::string                 boss_key;
    std::string                 boss_name;
    std::string                 boss_image;
    int                         boss_hp        = 0;
    int                         boss_max_hp    = 0;
    int                         boss_atk       = 0;
    int                         boss_def       = 0;
    std::vector<RaidPlayer>     players;
    int                         current_player = 0;  // index into players
    int                         round          = 1;
    bool                        boss_turn      = false; // true = boss acts next
    bool                        block_active        = false;  // 防禦 used this round
    bool                        block_is_true       = false;  // 防禦是否由真名熊王貝奧武夫觸發（減傷比例較高）
    bool                        round_first_action  = true;   // 先鋒：每輪第一個出手
    bool                        speed_extra_pending = false;  // 迅捷：extra turn queued
    bool                        last_boss_aoe       = false;  // 防連續 AOE 保護
    bool                        last_boss_single    = false;  // 單體後禁 AOE+單體
    int                         poison_turns   = 0;  // 大蛇丸靈魂寶珠：boss 劇毒debuff剩餘回合數（重新命中直接覆蓋成5，不疊加）
    int                         poison_dmg     = 0;  // 劇毒debuff每回合傷害（命中當下攻擊力的10%）
    bool                        boss_stunned   = false; // 呀呀撕裂的部分衣角/星輝霓裳：boss 下回合無法行動（不會疊加）
    // battlecry: src player uid -> target player idx
    std::map<dpp::snowflake, int> battlecry_pending;
    // cry target picking: src uid is waiting for target selection
    dpp::snowflake              cry_pending_uid = 0;
    std::string                 log_line;
    time_t                      started_at     = 0;
    dpp::timer                  timer_id       = 0;
    bool                        game_over      = false;
    bool                        victory        = false;
    bool                        practice_mode  = false;
    std::set<dpp::snowflake>    lifegoddess_used_by;      // 生命女神的寶珠：各玩家是否已使用（每人每場限1次）
};

// ─── 暗黑龍王 ─────────────────────────────────────────────────────────────────

struct DDHead {
    std::string name;
    int hp       = 0;
    int max_hp   = 0;
    int atk      = 0;
    int def      = 0;
    bool alive   = true;
    int skill_idx      = 0;    // 左/右頭技能輪轉 index（0-3）
    int chain_cd       = 0;    // 中頭：黑暗鎖鍊冷卻（1回合間隔）
    int rage_turns     = 0;    // 右頭：狂暴剩餘回合
    bool rage_triggered = false; // 右頭：已進入狂暴（只觸發一次）
    int poison_turns   = 0;    // 大蛇丸靈魂寶珠：這顆頭的劇毒debuff剩餘回合數（重新命中直接覆蓋成5，不疊加）
    int poison_dmg     = 0;    // 劇毒debuff每回合傷害（命中當下攻擊力的10%）
};

struct DDPlayer {
    dpp::snowflake uid;
    std::string    display_name;
    std::string    avatar_url;
    int hp       = 0;
    int max_hp   = 0;
    int atk      = 0;
    int def      = 0;
    int crit_pct = 0; // 江湖套裝：爆擊率%
    int hermes_atk_pct = 100; int hermes_double_pct = 0; int hermes_crit_dmg_pct = 0; // 赫耳墨斯套裝
    std::string  orb_key;
    std::string  ring_key;         // equipped ring
    bool         clock_ring_used = false; // 鐘錶戒：本場是否已觸發過（每場限1次）
    bool         alive          = true;
    bool         at_altar       = false;
    int          stunned_turns  = 0;
    bool         power_skip     = false;
    bool         speed_extra_used = false;
    bool         has_bomb       = false;
    int          bomb_turns     = 0;        // 倒數回合（0=死亡）
    int          atk_down_turns = 0;        // 力量竊取剩餘回合
    int          def_down_turns = 0;        // 防禦瓦解剩餘回合
    bool         burning        = false;    // 燃燒狀態（下回合+10傷）
    bool         latus_orb_triggered = false;
    bool         underwear_first_atk_used = false; // 觀觀遺失的胖次：本場首次攻擊 +5 ATK 是否已用掉
};

struct DDGame {
    dpp::snowflake            channel_id;
    dpp::snowflake            msg_id         = 0;
    dpp::snowflake            host_uid       = 0; // 開房者：唯一能按「放棄討伐」的人
    std::vector<DDPlayer>     players;
    std::array<DDHead, 3>     heads;         // [0]=左頭 [1]=中頭 [2]=右頭
    int                       altar_hp       = 3;    // 祭壇血量（0=毀滅）
    int                       altar_counter  = 0;    // 連續有人在祭壇的 boss 回合數
    bool                      atk_triple     = false; // 祭壇毀滅後 ATK×3
    int                       current_player = 0;
    int                       round          = 1;
    bool                      boss_turn      = false;
    bool                      game_over      = false;
    bool                      victory        = false;
    bool                      practice_mode  = false;
    bool                      block_active   = false;
    bool                      block_is_true  = false; // 防禦是否由真名熊王貝奧武夫觸發（減傷比例較高）
    bool                      round_first_action = true;
    bool                      speed_extra_pending = false;
    int                       bomb_cooldown  = 4;    // 中頭投彈冷卻（4~5回合）
    int                       selected_head  = -1;   // 玩家選擇的目標頭部
    bool                      boss_stunned   = false; // 呀呀撕裂的部分衣角/星輝霓裳：boss 下回合整輪無法行動（不會疊加）
    std::string               log_line;
    time_t                    started_at     = 0;
    dpp::timer                timer_id       = 0;
    std::set<dpp::snowflake>  lifegoddess_used_by;      // 生命女神的寶珠：各玩家是否已使用（每人每場限1次）
};

// ─── Dice game ────────────────────────────────────────────────────────────────

struct DiceGame {
    uint64_t       id;
    dpp::snowflake uid;
    dpp::snowflake ch;
    int64_t        bet;
    int            choice     = 0;
    std::string    avatar_url;
    std::string    display_name;
};

// ─── 轉盤 ─────────────────────────────────────────────────────────────────

struct EuRouletteGame {
    uint64_t       id;
    dpp::snowflake uid;
    dpp::snowflake ch;
    dpp::snowflake msg_id = 0;
    int64_t        bet;
    std::string    bet_type;    // "red"|"black"|"odd"|"even"|"low"|"high"|"number"
    int            bet_number = -1; // 0~36，只有 bet_type=="number" 時有效
    int            result     = -1; // 開獎結果（下注確認當下就決定，動畫只是揭曉過程）
    int            spin_frame    = 0;  // 目前跑到第幾格動畫
    int            last_display  = -1; // 上一幀顯示的格子，確保每幀不重複
    dpp::timer     timer_id      = 0;
    std::string    avatar_url;
    std::string    display_name;
};

// 迷你輪盤：多人模式（多人押注同一局，籌碼自訂）
struct EuRouletteMultiPlayer {
    dpp::snowflake uid;
    std::string    display_name;
    std::string    avatar_url;
    int64_t        bet      = 0;
    std::string    bet_type; // 空字串＝尚未選色，開獎時視為棄權（不退還）
};
struct EuRouletteMultiGame {
    uint64_t       id;
    dpp::snowflake host_uid;
    dpp::snowflake ch;
    dpp::snowflake msg_id = 0;
    std::vector<EuRouletteMultiPlayer> players;
    int            result       = -1; // -1＝尚未開獎（房間開放中）
    int            spin_frame   = 0;
    int            last_display = -1;
    dpp::timer     timer_id     = 0;
};

// ─── Blackjack ────────────────────────────────────────────────────────────────

struct BJCard {
    int rank; // 1=A 2-10 11=J 12=Q 13=K
    int suit; // 0=♠ 1=♥ 2=♦ 3=♣
};

struct BJHand {
    std::vector<BJCard> cards;
    bool doubled = false;
    bool done    = false;
};

struct BJGame {
    uint64_t       id;
    dpp::snowflake user_id, channel_id, msg_id;
    int64_t        bet;
    std::vector<BJCard> deck;
    BJHand         main_hand;
    BJHand         split_hand;
    bool           has_split    = false;
    bool           split_active = false;
    std::vector<BJCard> dealer_cards;
    bool           game_over    = false;
    std::string    avatar_url;
    std::string    display_name;
};

// ─── 射龍門 ────────────────────────────────────────────────────────────────────

struct ShootStats {
    int     wins   = 0;
    int     losses = 0;
    int     bumps  = 0;   // 撞柱次數
    int     passes = 0;   // PASS 次數
    int64_t profit = 0;
};

struct ShootGame {
    dpp::snowflake uid;
    dpp::snowflake channel_id;
    dpp::snowflake msg_id;
    int64_t bet = 0;
    int c1 = 0; // 0-51: rank=c/4+1 (1=A..13=K), suit=c%4 (0=♠1=♥2=♦3=♣)
    int c2 = 0;
    std::string avatar_url;
    std::string display_name;
};

// ─── 火箭升空 ──────────────────────────────────────────────────────────────────

struct RocketStats {
    int     wins   = 0;
    int     losses = 0;
    int64_t profit = 0;
};

struct RocketGame {
    dpp::snowflake uid;
    dpp::snowflake channel_id;
    int64_t        bet      = 0;
    int            presses  = 0;   // 0-10
    std::string    avatar_url;
    std::string    display_name;
};

// ─── 刮刮樂 ──────────────────────────────────────────────────────────────────

struct ScratchStats {
    int     wins   = 0;
    int     losses = 0;
    int64_t profit = 0;
};

struct WolfPlayerStats {
    int good_games = 0;
    int good_wins  = 0;
    int bad_games  = 0;
    int bad_wins   = 0;
};

struct ONWStats {
    int wolf_games    = 0;
    int wolf_wins     = 0;
    int village_games = 0;
    int village_wins  = 0;
    int tanner_games  = 0;
    int tanner_wins   = 0;
};

// sq[i]: -1=炸彈, 0=空格, 10=1x, 15=1.5x, 20=2x
struct ScratchGame {
    dpp::snowflake     uid;
    dpp::snowflake     channel_id;
    int64_t            bet           = 0;
    int64_t            total_paid    = 0;  // bet × (1 + extra_scratches)
    std::array<int, 9> sq            = {};
    uint16_t           revealed      = 0;  // bitmask
    int                safe_scratches = 0; // non-bomb squares revealed
    bool               extra_mode    = false; // paid for 1 extra scratch, waiting to use
    int                extra_count   = 0;    // how many extra scratches used (max 4)
    int64_t            charged       = 0;    // 已經實際從籌碼扣掉的金額（開局押注＋追加費）；舊存檔沒有＝0
    std::string        avatar_url;
    std::string        display_name;
    time_t             created_at    = 0; // 用於偵測卡住的殘留遊戲（例如私訊拒收導致訊息沒送到玩家手上）
};

// ─── Global state ─────────────────────────────────────────────────────────────

inline Config cfg;
inline std::atomic<uint64_t> giveaway_counter{1};
inline std::atomic<uint64_t> bj_counter{1};

inline std::map<dpp::snowflake, dpp::snowflake> msg_owner;
inline std::map<dpp::snowflake, ActiveMsg>      user_active_msg;
inline std::map<uint64_t, Giveaway>             giveaways;
inline std::map<dpp::snowflake, ChipData>       chip_data;
inline std::map<dpp::snowflake, BankData>       bank_data;
inline std::map<uint64_t, BJGame>               bj_games;
inline std::map<dpp::snowflake, uint64_t>       user_bj; // uid -> game id
inline std::map<uint64_t, std::string>          emoji_tag_map;       // emoji_id   -> "<:name:id>"
inline std::map<std::string, std::string>       emoji_name_map;      // emoji_name -> "<:name:id>"
struct WarnRecord {
    time_t      timestamp = 0;
    std::string reason;
};
inline std::map<dpp::snowflake, std::vector<WarnRecord>> warn_data;
inline std::map<dpp::snowflake, BJStats>        bj_stats_data;
inline std::map<dpp::snowflake, DiceStats>      dice_stats_data;
inline std::map<uint64_t, PendingTransfer>      pending_transfers;
inline std::atomic<uint64_t>                    transfer_counter{1};
inline std::map<uint64_t, DiceGame>             dice_games;
inline std::map<dpp::snowflake, uint64_t>       user_dice;
inline std::atomic<uint64_t>                    dice_counter{1};
inline std::map<uint64_t, EuRouletteGame>       euroulette_games;
inline std::map<dpp::snowflake, uint64_t>       user_euroulette;
inline std::atomic<uint64_t>                    euroulette_counter{1};
inline std::map<dpp::snowflake, EuRouletteStats> euroulette_stats_data;
inline std::map<uint64_t, EuRouletteMultiGame>  euroulette_multi_games;
inline std::atomic<uint64_t>                    euroulette_multi_counter{1};
inline std::map<dpp::snowflake, MapleCharacter> maple_data;

// 強化裝備交易用：enh_items[].id 只在「同一個角色內」唯一，不是全域唯一道具ID，不能直接塞進
// !交易／/交易 既有的「整數道具ID」協議裡——用一個遠高於任何真實道具ID的區段，編成
// 「交易用臨時ID」(MV_ENH_TRADE_ID_BASE + enh_id)，只在交易當下搭配「是誰的」uid 解讀，
// 交易成立後這個臨時ID就沒意義了（對方會拿到一個全新的 enh_items[].id）。
// 放在 types.h（不是 handler_decls.h）是因為 maple.h 也會用到，而大部分 .cpp 的 include
// 順序是 maple.h 排在 handler_decls.h 前面，放那裡會變成「用到還沒宣告的東西」。
static const int MV_ENH_TRADE_ID_BASE = 900000000;
inline bool mv_is_enh_trade_id(int id)      { return id >= MV_ENH_TRADE_ID_BASE; }
inline int  mv_enh_id_from_trade_id(int id) { return id - MV_ENH_TRADE_ID_BASE; }
inline int  mv_enh_trade_id(int enh_id)     { return MV_ENH_TRADE_ID_BASE + enh_id; }
// 強化實例 ↔ JSON（楓之谷存檔、拍賣行掛售中的強化裝備共用同一套欄位）。定義在 handlers_maple.cpp。
nlohmann::json mv_enh_to_json(const MapleEnhItem& e);
MapleEnhItem   mv_enh_from_json(const nlohmann::json& j);

// ─── 楓之谷世界：野外首領（全服共用一隻，前3個擊殺完成的人獲得獎勵，湊滿3人才開始算重生）───
struct MapleWorldBossState {
    time_t dead_since = 0; // 0＝從未關閉過本輪（一開始就是生成中）；>0＝本輪湊滿3人關閉的時間，過了重生間隔才會開新一輪
    int    round_kills = 0; // 本輪（dead_since 代表的這個區間）已經有幾人完成擊殺，滿3人就關閉本輪、round_kills 歸零給下一輪用
    int    respawn_secs = 0; // 本輪關閉當下隨機決定的實際重生秒數（區域設定的是分鐘範圍，這裡存實際擲出來的那個值）
    int64_t total_kills = 0; // 這隻首領累計被討伐幾隻了（每次湊滿3人關閉一輪就 +1，不是每個人 +1）
};
inline std::map<std::string, MapleWorldBossState> maple_wb_state; // key=區域key

// ─── 楓之谷世界：限時經驗活動（管理員設定，全服共用一個時段）────────────────────
struct MapleExpEventState {
    double mult  = 1.0; // 冒險經驗值倍率，1.0＝沒有活動
    time_t start = 0;   // 活動開始時間（用來跟玩家冒險的起訖時間算重疊區間，按比例套用倍率）
    time_t until = 0;   // 活動結束時間，0或已過期＝沒有活動
    // 依等級分段的倍率：{等級上限, 倍率}，由小到大，最後一段上限固定 9999；空＝全等級統一用 mult。
    // 有分段時 mult 存「最高那一段」的倍率，讓其他「mult > 1 才算有活動」的判斷照舊能用。
    std::vector<std::pair<int, double>> tiers;
};
inline MapleExpEventState maple_exp_event;
// 已經結束、或被下一場新活動取代掉的經驗活動視窗記錄。
// 冒險沒有時間上限，可能橫跨好幾場活動；只保留單一個 maple_exp_event 的話，
// 開新的一場會讓「前一場活動期間累積的倍率」在結算時被忘記，所以另外存一份歷史，結算時全部一起算重疊。
struct MapleExpEventWindow { double mult; time_t start, until; std::vector<std::pair<int, double>> tiers; };
// 某等級實際吃到的活動倍率（沒有分段就是統一倍率；等級超過所有分段回傳 1）
inline double exp_tier_mult(const std::vector<std::pair<int, double>>& tiers, double flat, int level) {
    if (tiers.empty()) return flat;
    for (auto& t : tiers) if (level <= t.first) return t.second;
    return 1.0;
}
inline std::string exp_fmt_num(double v) {
    char buf[32]; snprintf(buf, sizeof(buf), "%.2f", v);
    std::string s(buf);
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s;
}
// 活動說明文字：統一倍率「×2」；分段「70級以下 ×4｜71～120級 ×3｜…｜131級以上 ×2」
inline std::string exp_tiers_desc(const std::vector<std::pair<int, double>>& tiers, double flat) {
    if (tiers.empty()) return "×" + exp_fmt_num(flat);
    std::string out; int prev = 0;
    for (size_t i = 0; i < tiers.size(); i++) {
        if (i) out += "｜";
        bool last = tiers[i].first >= 9999;
        if (last)          out += std::to_string(prev + 1) + "級以上";
        else if (i == 0)   out += std::to_string(tiers[i].first) + "級以下";
        else               out += std::to_string(prev + 1) + "～" + std::to_string(tiers[i].first) + "級";
        out += " ×" + exp_fmt_num(tiers[i].second);
        prev = tiers[i].first;
    }
    return out;
}
// 解析倍率參數：純數字＝統一倍率；「70:4,120:3,130:2.5,2」＝70級以下4倍、120級以下3倍、130級以下2.5倍、其餘2倍
// 回傳 true＝成功（tiers 空＝統一倍率，flat 是倍率；有分段時 flat＝最高倍率）；false＝格式錯誤（err 有原因）
inline bool exp_tiers_parse(std::string s, std::vector<std::pair<int, double>>& tiers, double& flat, std::string& err) {
    tiers.clear(); flat = 0; err.clear();
    auto rep = [&](const std::string& a, const std::string& b) { size_t p; while ((p = s.find(a)) != std::string::npos) s.replace(p, a.size(), b); };
    rep("：", ":"); rep("，", ","); rep("、", ",");
    if (s.find(':') == std::string::npos && s.find(',') == std::string::npos) {
        try { flat = std::stod(s); } catch (...) { flat = 0; }
        return true;
    }
    std::vector<std::string> parts; { std::string cur; for (char ch : s) { if (ch == ',') { parts.push_back(cur); cur.clear(); } else cur += ch; } parts.push_back(cur); }
    int prev = 0; double best = 0; bool has_rest = false;
    for (size_t i = 0; i < parts.size(); i++) {
        const std::string& p = parts[i];
        size_t c = p.find(':');
        try {
            if (c == std::string::npos) {
                if (i + 1 != parts.size()) { err = "只有最後一段可以不寫等級（代表其餘等級）"; return false; }
                double m = std::stod(p); if (m <= 0) { err = "倍率要大於 0"; return false; }
                tiers.push_back({9999, m}); best = std::max(best, m); has_rest = true;
            } else {
                int lv = std::stoi(p.substr(0, c)); double m = std::stod(p.substr(c + 1));
                if (lv <= prev || lv >= 9999) { err = "等級要由小到大排列"; return false; }
                if (m <= 0) { err = "倍率要大於 0"; return false; }
                tiers.push_back({lv, m}); best = std::max(best, m); prev = lv;
            }
        } catch (...) { err = "格式錯誤：「" + p + "」"; return false; }
    }
    if (!has_rest) tiers.push_back({9999, 1.0}); // 最後一段沒寫＝其餘等級沒有加成
    flat = best;
    return true;
}
inline std::string exp_tiers_encode(const std::vector<std::pair<int, double>>& tiers) {
    std::string out;
    for (auto& t : tiers) { if (!out.empty()) out += "."; out += std::to_string(t.first) + "-" + std::to_string((int64_t)std::llround(t.second * 100)); }
    return out;
}
inline std::vector<std::pair<int, double>> exp_tiers_decode(const std::string& s) {
    std::vector<std::pair<int, double>> r; size_t pos = 0;
    while (pos < s.size()) {
        size_t e = s.find('.', pos); std::string tok = s.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
        size_t d = tok.find('-');
        try { if (d != std::string::npos) r.push_back({std::stoi(tok.substr(0, d)), std::stoll(tok.substr(d + 1)) / 100.0}); } catch (...) {}
        if (e == std::string::npos) break; pos = e + 1;
    }
    return r;
}
// 個人經驗倍率（擁有者私下設定，key＝玩家uid）：見 maple.h 的 maple_personal_exp 說明
inline std::map<uint64_t, MapleExpEventWindow> maple_personal_exp;
inline std::vector<MapleExpEventWindow> maple_exp_event_history;

// ─── 楓之谷世界：野外首領掉落活動（管理員設定，全服共用）──────────────────────────
// 活動期間擊殺野外首領，原本的掉落表不擲骰，改成直接給 mult 個「那隻首領的寶箱」（瘋幣、經驗值照常）。
struct MapleDropEventState {
    int    mult  = 0; // 每次擊殺給幾個寶箱（2 或 3），0＝沒有活動
    time_t until = 0; // 活動結束時間，0或已過期＝沒有活動
};
inline MapleDropEventState maple_drop_event;

// ─── 楓之谷世界：突襲首領（多人組隊房間，開始後自動討伐，隊長結算、全員各自獨立roll掉落）──
struct MapleRaidMember {
    dpp::snowflake uid;
    std::string    display_name;
    bool           claim = true;   // 這場結算要不要消耗領獎次數領獎（只有不限次數的玩家可以關掉＝只幫打）
};
struct MapleRaidRoom {
    std::string      id;
    std::string      boss_key;
    dpp::snowflake   leader_uid;
    dpp::snowflake   channel_id;              // 結算公告要發去哪個頻道
    std::vector<MapleRaidMember> members;     // 含隊長，上限6人
    std::string      state = "waiting";       // waiting(招募中) / fighting(討伐中) / won(已擊敗待結算)
    int64_t          team_dps_x100 = 0;       // 開始討伐當下鎖定的隊伍總DPS×100（避免存浮點數），之後不會再變
    int64_t          accum_secs    = 0;       // 已經累積的「有效討伐秒數」（暫停時凍結在這個數字）
    time_t           resume_at     = 0;       // >0＝正在跑，從這個時間點繼續累加；0＝暫停中，等任一人簽到
    int              checkin_turn  = 0;        // 輪流指定簽到：members[checkin_turn % members.size()] 是目前這輪唯一能按簽到的人；每次成功簽到後 +1 輪下一位
    time_t           created_at    = 0;
    // 傷害改成分段累計（倍率會變動）：accum_secs 之前已打掉的血量，之後的部分 = 秒數 × DPS × 倍率
    double           accum_dmg     = 0.0;
    int              dmg_mult_x10  = 10;       // 目前增傷倍率×10（10＝不增傷）
    // 隨機點名簽到（首領 checkin_count >= 2）：這一輪還沒簽到的被點名者，全部簽完才會繼續
    std::vector<dpp::snowflake> checkin_pending;
    // 聖盾護鎧（主教四轉）：已經跳過幾次簽到關卡了，上限是隊伍裡這個技能的最高等級(1~3)；
    // 跳過那一刻到下一次「真正」簽到完成為止，shield_buff_active=true（全隊首領傷害+10%）
    // 三人模式（目前只有殘暴炎魔）：房間上限3人（假人也佔1格），輪盤對決只有一輪，輸了不換人重試
    bool trio_mode           = false;
    int  shield_skips_used   = 0;
    bool shield_buff_active  = false;
    // 猜數字（首領 guess_game，幾A幾B）：每 MAPLE_RAID_GUESS_INTERVAL_SEC 有效秒觸發一次，猜的期間暫停計時
    int64_t          next_guess_secs = 0;      // 下一次猜數字在第幾個有效秒觸發
    bool             guess_active  = false;
    dpp::snowflake   guess_uid     = 0;
    std::string      guess_secret;             // 4 個不重複數字
    std::vector<std::pair<std::string,std::string>> guess_history; // 這一輪的 {猜測, xAyB}
    std::string      guess_note;               // 最近一次猜數字的結果說明（顯示用）
    // 全員點名簽到（首領 full_checkin12）：每 MAPLE_RAID_FULLCHECKIN_INTERVAL_SEC 有效秒觸發一次，
    // 隊伍每個人都要各自簽到才會繼續，跟 checkin_pending（5分鐘單人點名）是兩套各自獨立的關卡。
    std::vector<dpp::snowflake> fullcheckin_pending;
    // 俄羅斯輪盤對決（首領 roulette_duel）：每 MAPLE_RAID_ROULETTE_INTERVAL_SEC 有效秒觸發一次，真的暫停計時、
    // 跑一場互動對決（玩家自己按開槍/過，不是瞬間算完）。規則跟 !輪盤 同一套：6發1顆子彈，連續同一人的回合可以
    // 一直開槍到自己選擇「過」為止（至少要開1槍才能過），開了第5發存活的人不能自己開第6發（強制過，一定換對方開）。
    // 炎魔固定每回合只開1槍就過。贏了：炎魔扣最大血量3%、5分鐘全隊×2、贏家本人×5；
    // 中彈的人8分鐘無法輸出，第一人輸了可按「呼叫 XXX 幫忙」換另一個隊友重試（三人模式／沒有其他人則不重試）。
    // 每場對決可用一次「作弊！」（這一發改打炎魔，有子彈就直接獲勝；用完可以正常過）；隊伍有主教「復甦之光」時，整場突襲第一次中彈改判為獲勝。
    bool             rd_active              = false; // 目前是不是有輪盤對決正在進行（暫停計時）
    dpp::snowflake   rd_uid                 = 0;     // 目前對決中的玩家
    dpp::snowflake   rd_first_uid           = 0;     // 這一輪第一個被點到的人（重試時排除、兩敗時兩人一起禁輸出）
    bool             rd_is_retry            = false; // 目前這場是不是「第一人輸了换人」的第二場
    int              rd_bullet_chamber      = 0;     // 子彈在第幾發（1-6），不顯示給玩家
    int              rd_current_chamber     = 1;     // 下一發要開第幾發
    dpp::snowflake   rd_chamber5_shooter    = 0;     // 開了第5發且存活的是哪個玩家（0＝還沒發生，或是電腦開的見下面那個flag）
    bool             rd_chamber5_by_computer = false; // 第5發是不是電腦開的且存活
    bool             rd_player_turn         = true;  // 目前是玩家的回合還是電腦的回合
    int              rd_shots_this_turn     = 0;     // 玩家這個回合（還沒過）已經開了幾槍，至少開1槍才能選「過」
    std::vector<std::string> rd_log;                 // 這場對決目前為止的過程記錄（顯示用）
    dpp::snowflake   rd_call_uid            = 0;     // 第一人輸了、等玩家按「呼叫 XXX 幫忙」才開始重試的下一位（0＝沒有在等）
    bool             rd_cheat_used          = false; // 這場對決的「作弊！」用掉了沒（每場對決一次）
    bool             revive_used            = false; // 主教「復甦之光」這場突襲用掉了沒（炎魔：第一次中彈改判獲勝；西格諾斯：第一次猜中傷害再×2）
    dpp::snowflake   dmg_winner_uid         = 0;     // 輪盤對決贏家：雙倍期間他本人傷害 ×5（0＝沒有）
    int64_t          dmg_mult_until_secs    = -1; // dmg_mult_x10 的雙倍效果在第幾個有效秒失效（-1＝目前沒有在倒數）
    int64_t          dmg_disabled_until_secs = -1; // dmg_disabled_uids 的禁輸出效果在第幾個有效秒失效
    std::vector<dpp::snowflake> dmg_disabled_uids; // 目前被禁止輸出的最多2人（空＝沒有人被禁）
    std::string      roulette_note;            // 最近一次輪盤對決的結果說明（顯示用）
    bool             has_companion = false;    // 隊長是否帶上假人夥伴頂替一個位置（只有隊長可以開關，佔用1個名額）
};
inline std::map<std::string, MapleRaidRoom> maple_raid_rooms; // key = room id
inline std::atomic<uint64_t> maple_raid_room_seq{1};
inline std::vector<PurchaseRecord>              purchase_records;
inline std::atomic<uint64_t>                    purchase_counter{1};
inline std::map<dpp::snowflake, Pet>            pet_data;
// 加負面狀態用：沒有寵物的人回傳一隻丟棄用的假寵物，不會因為 pet_data[uid] 自動生出空白蛋（需持有 data_mutex）
inline Pet& pet_or_discard(dpp::snowflake uid) {
    auto it = pet_data.find(uid);
    if (it != pet_data.end()) return it->second;
    static Pet discard; discard = Pet{}; return discard;
}
inline std::map<dpp::snowflake, std::map<std::string,int>> inventory_data;
inline std::map<uint64_t, int>                              gacha_pity_data; // 一般池保底計數器
inline std::map<uint64_t, int>                              gacha_hero_pity_data; // 俠客之路池保底計數器（獨立計算）
inline std::map<uint64_t, int>                              gacha_inari_pity_data; // 稻荷神的寶庫保底計數器（獨立計算）
inline std::map<uint64_t, int>                              gacha_mystery_pity_data; // 神秘轉蛋池保底計數器（獨立計算，尚未開放）
inline std::map<dpp::snowflake, ShootGame>      shoot_games;
inline std::map<dpp::snowflake, ShootStats>     shoot_stats_data;
inline std::map<dpp::snowflake, RocketGame>     rocket_games;
inline std::map<dpp::snowflake, RocketStats>    rocket_stats_data;
inline std::map<dpp::snowflake, ScratchGame>    scratch_games;
inline std::map<dpp::snowflake, ScratchStats>   scratch_stats_data;
inline std::map<dpp::snowflake, WolfPlayerStats> wolf_player_stats_data;
inline std::map<dpp::snowflake, ONWStats>           onw_stats_data;
inline std::map<dpp::snowflake, PlayerEquipment>    equipped_data;
inline std::map<dpp::snowflake, std::set<std::string>> hunt_clear_data;
inline std::map<dpp::snowflake, MonsterHuntGame>    monster_hunt_games;
inline std::map<dpp::snowflake, VillageGame>        village_games;
inline std::map<dpp::snowflake, AdventureSetup>     adv_setups;
inline std::map<dpp::snowflake, AdventureGame>      adv_games;
inline std::map<dpp::snowflake, RaidRoom>           raid_rooms;

// 左邊畫個龍的柴犬百科全書：全球唯一道具，次數全域計算（不因交易換人重置），用 data_mutex 保護
inline int g_dogbook_week      = 0;
inline int g_dogbook_uses_left = 0;

// 華瑄的變身密藥：全球歷史累計已掉落瓶數（含已喝掉的），上限100瓶，喝掉不會釋出名額，用 data_mutex 保護
inline int g_tj_potion_granted = 0;

// 寵物聖物加成（需持有 data_mutex 呼叫）
inline int col_pet_atk_bonus(dpp::snowflake uid) {
    auto it = inventory_data.find(uid); if (it == inventory_data.end()) return 0;
    auto jt = it->second.find("col_shark_relic");
    return (jt != it->second.end() && jt->second > 0) ? 1 : 0;
}
inline int col_pet_def_bonus(dpp::snowflake uid) {
    auto it = inventory_data.find(uid); if (it == inventory_data.end()) return 0;
    auto jt = it->second.find("col_penguin_relic");
    return (jt != it->second.end() && jt->second > 0) ? 1 : 0;
}
// 收藏套組完成判定（需持有 data_mutex 呼叫）——搬到 col_pet_hp_bonus 前面，因為扭曲叢林初級套組加成要在那裡用到
inline bool col_all_owned(dpp::snowflake uid, std::initializer_list<const char*> keys) {
    auto it = inventory_data.find(uid); if (it == inventory_data.end()) return false;
    for (auto k : keys) { auto jt = it->second.find(k); if (jt == it->second.end() || jt->second <= 0) return false; }
    return true;
}
// 扭曲叢林 初級套組（木妖系列7件）：寵物生命值 +5（固定值，跟koala聖物一樣直接疊加）
inline bool col_set_twisted_basic(dpp::snowflake uid) {
    return col_all_owned(uid, {"col_tj_jade_axe","col_tj_obsidian_axe","col_tj_golden_axe","col_tj_bronze_axe",
                                "col_tj_cupid_bow","col_tj_brown_rod","col_tj_lava_flame"});
}
// 扭曲叢林 中級套組（哈維系列7件）：寵物防禦力的「強化」效果翻倍
inline bool col_set_twisted_mid(dpp::snowflake uid) {
    return col_all_owned(uid, {"col_tj_rose_cape","col_tj_crystal_armor","col_tj_python_gauntlet","col_tj_gold_crown",
                                "col_tj_sunset_shackle","col_tj_soil_shield","col_tj_black_cape"});
}
// 扭曲叢林 高級套組（半人馬+食物系列6件）：寵物攻擊力的「強化」效果翻倍
inline bool col_set_twisted_adv(dpp::snowflake uid) {
    return col_all_owned(uid, {"col_tj_grilled_meat","col_tj_fried_worm","col_tj_moss_mushroom",
                                "col_tj_ice_blade","col_tj_flame_spear","col_tj_dark_sword"});
}
inline int col_pet_hp_bonus(dpp::snowflake uid) {
    auto it = inventory_data.find(uid); if (it == inventory_data.end()) return 0;
    int bonus = 0;
    auto jt = it->second.find("col_koala_relic");
    if (jt != it->second.end() && jt->second > 0) bonus += 10;
    if (col_set_twisted_basic(uid)) bonus += 5;
    bonus += pet_data.count(uid) ? pet_data.at(uid).bonus_hp : 0; // 華瑄的變身密藥：每喝一瓶永久+1
    return bonus;
}

// 初級：寵物攻擊力 ×1.01
inline bool col_set_mushroom_basic(dpp::snowflake uid) { return col_all_owned(uid, {"col_ms_handkerchief","col_gm_beret","col_sm_spine"}); }
// 初級：寵物生命值 ×1.01
inline bool col_set_water_basic(dpp::snowflake uid)    { return col_all_owned(uid, {"col_gwl_popsicle","col_bwl_cake"}); }
// 初級：寵物防禦力 ×1.02
inline bool col_set_ghost_basic(dpp::snowflake uid)    { return col_all_owned(uid, {"col_ghost_heels","col_kappa_cucumber","col_zombie_eyepatch","col_ghost_cloak"}); }
// 中級：探險時長 -1%（三區各一）
inline bool col_set_mushroom_mid(dpp::snowflake uid)   { return col_all_owned(uid, {"col_bm_tear","col_zm_cheese"}); }
inline bool col_set_water_mid(dpp::snowflake uid)      { return col_all_owned(uid, {"col_dwl_tiramisu","col_rwl_velvet"}); }
inline bool col_set_ghost_mid(dpp::snowflake uid)      { return col_all_owned(uid, {"col_witch_broom"}); }
inline int col_adv_reduction_count(dpp::snowflake uid) {
    return (col_set_mushroom_mid(uid)?1:0)+(col_set_water_mid(uid)?1:0)+(col_set_ghost_mid(uid)?1:0);
}
// BB自然博物館：Xu的探險放大鏡，持有時探索時長額外 -5%（跟上面的 -1% 疊乘各自獨立相乘）
inline bool col_has_bb_magnifier(dpp::snowflake uid) {
    auto it = inventory_data.find(uid);
    return it != inventory_data.end() && it->second.count("col_bb_magnifier") && it->second.at("col_bb_magnifier") > 0;
}
// 赤龍山脈：貓哥的戀愛教典，持有時轉帳／交易免手續費、虛擬商店95折（需持有 data_mutex 呼叫）
inline bool col_has_lovebook(dpp::snowflake uid) {
    auto it = inventory_data.find(uid);
    return it != inventory_data.end() && it->second.count("col_rd_lovebook") && it->second.at("col_rd_lovebook") > 0;
}
// 高級
inline bool col_set_mushroom_adv(dpp::snowflake uid)   { return col_all_owned(uid, {"col_mushroom_head","col_mb_crown","col_mb_staff"}); }
inline bool col_set_water_adv(dpp::snowflake uid)      { return col_all_owned(uid, {"col_awl_avocado","col_sqwl_brownie","col_ywl_caramel"}); }
inline bool col_set_ghost_adv(dpp::snowflake uid)      { return col_all_owned(uid, {"col_demon_tear","col_demon_heart","col_demon_horn","col_demon_costume"}); }

// BB自然博物館：初級強化成功率+5%／中級狩獵與王團獎勵+3%／高級銀行借款利率-0.5%
inline bool col_set_bb_basic(dpp::snowflake uid) { return col_all_owned(uid, {"col_bb_pink_cup","col_bb_desk_terror","col_bb_signus_chalice","col_bb_mercury_staff"}); }
inline bool col_set_bb_mid(dpp::snowflake uid)   { return col_all_owned(uid, {"col_bb_horn","col_bb_death_ring","col_bb_ski"}); }
inline bool col_set_bb_adv(dpp::snowflake uid)   { return col_all_owned(uid, {"col_bb_blood_gem","col_bb_bracelet","col_bb_mirror"}); }

// 赤龍山脈：初級強化所需金額-5%／中級-10%／高級-15%（同乘區，加總後一次套用）
inline bool col_set_rd_basic(dpp::snowflake uid) { return col_all_owned(uid, {"col_rd_amber","col_rd_claw","col_rd_azurescale","col_rd_azuremarrow","col_rd_earthbone","col_rd_earthblood"}); }
inline bool col_set_rd_mid(dpp::snowflake uid)   { return col_all_owned(uid, {"col_rd_iceeye","col_rd_icescale","col_rd_blackwing","col_rd_blackeye","col_rd_demonclaw","col_rd_demoneye","col_rd_rainbow"}); }
inline bool col_set_rd_adv(dpp::snowflake uid)   { return col_all_owned(uid, {"col_rd_azureorb","col_rd_redorb","col_rd_iceorb","col_rd_blackorb","col_rd_demonorb","col_rd_earthorb"}); }

// 初級套組 + 強化等級的攻/血/防加成，共用同一個「乘區」相加，最後一次套用乘法
// （而非逐一連乘取整）。以後同類加成變多時直接在這裡加一行 += 即可，不會因多次
// 連乘造成誤差或超出預期倍率。防禦力的強化是固定值（非百分比），獨立疊加。
inline void apply_pet_basic_set_bonus(dpp::snowflake uid, const Pet& pet, int& atk, int& hp, int& max_hp, int& def) {
    double atk_mult = 0.0, hp_mult = 0.0, def_mult = 0.0;
    if (col_set_mushroom_basic(uid)) atk_mult += 0.01;
    if (col_set_water_basic(uid))    hp_mult  += 0.01;
    if (col_set_ghost_basic(uid))    def_mult += 0.02;
    // 扭曲叢林高級套組：強化攻擊效果翻倍／中級套組：強化防禦效果翻倍
    int enh_atk_eff = pet.enh_atk * (col_set_twisted_adv(uid) ? 2 : 1);
    int enh_def_eff = pet.enh_def * (col_set_twisted_mid(uid) ? 2 : 1);
    atk_mult += enh_atk_eff * 0.01;
    hp_mult  += pet.enh_hp  * 0.01;
    if (atk_mult > 0) atk = (int)std::ceil(atk * (1.0 + atk_mult));
    if (hp_mult  > 0) { hp = (int)std::ceil(hp * (1.0 + hp_mult)); max_hp = (int)std::ceil(max_hp * (1.0 + hp_mult)); }
    def += enh_def_eff / 2; // 強化的固定值先併入基礎防禦力，收藏的 % 加成才會一起吃到這部分
    if (def_mult > 0) def = (int)std::ceil(def * (1.0 + def_mult));
}

// 背包分頁的返回按鈕（V2 訊息用）
inline void add_bag_home_button(dpp::message& msg, dpp::snowflake uid) {
    std::string uid_s = std::to_string((uint64_t)uid);
    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("📋 背包首頁").set_id("bag_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
}

// channel_id -> room
inline std::map<dpp::snowflake, RaidGame>           raid_games;       // channel_id -> game
inline std::map<dpp::snowflake, DDGame>             dd_games;         // channel_id -> game
inline std::atomic<uint64_t>                        raid_counter{1};
inline std::mutex                               data_mutex;
inline std::mutex                               io_mutex;   // serializes disk writes, held only during atomic_write

// 溫泉到期時結算：清掉所有負面狀態。原本只有打開「!寵物」頁面時才會結算，
// 導致泡完溫泉後若先去打工/狩獵/探險，讀到的還是結算前的舊狀態。
// 任何要讀 pet.statuses 做遊戲邏輯判定的地方，呼叫前都要先呼叫這個結算一次。需持有 data_mutex。
inline bool pet_resolve_onsen_locked(dpp::snowflake uid) {
    auto it = pet_data.find(uid);
    if (it == pet_data.end()) return false;
    if (it->second.onsen_end > 0 && it->second.onsen_end <= time(nullptr)) {
        it->second.statuses.clear();
        it->second.onsen_end = 0;
        it->second.onsen_pending_reward = true; // 讓下次打開寵物頁面時還能跑一次結果顯示／黃金釣竿抽獎
        return true;
    }
    return false;
}

// ─── 交易系統 ─────────────────────────────────────────────────────────────────

struct TradeOffer {
    uint64_t       id           = 0;
    dpp::snowflake from_uid;
    dpp::snowflake to_uid;
    dpp::snowflake channel_id;
    time_t         created_at   = 0;
    int            from_item_id = 0;  // 0 = no item
    int64_t        from_qty     = 1;  // from_item_id 的數量
    int64_t        from_chips   = 0;
    int64_t        from_coins   = 0;  // 瘋幣（楓之谷世界貨幣）
    int            to_item_id   = 0;  // 0 = no item
    int64_t        to_qty       = 1;  // to_item_id 的數量
    int64_t        to_chips     = 0;
    int64_t        to_coins     = 0;  // 瘋幣（楓之谷世界貨幣）
};
inline std::map<uint64_t, TradeOffer> trade_offers;
inline std::atomic<uint64_t>          trade_counter{1};

// ─── 拍賣行 ───────────────────────────────────────────────────────────────────
// 掛售(is_buy=false)：賣家的道具在刊登當下就先扣起來(玩家暫時不能用)，成交時直接給買家。
// 求售(is_buy=true)：買家出的錢在刊登當下就先扣起來，成交時直接給賣家。
// 兩種都支援取消，取消會把扣起來的東西/錢退回去。
struct AuctionListing {
    uint64_t       id         = 0;
    dpp::snowflake uid;                 // 刊登者（掛售＝賣家／求售＝買家）
    bool           is_buy     = false;  // false=掛售（賣道具收錢）／true=求售（收道具付錢）
    int            item_id    = 0;      // 道具數字ID（顯示、辨識用）
    std::string    item_key;            // 內部 key
    std::string    item_name;           // 下單當下的名稱快照（避免道具改名後對不上）
    int64_t        qty        = 1;
    std::string    currency;            // "chips"（籌碼）或 "coins"（瘋幣）
    int64_t        price      = 0;      // 這筆訂單的總金額（不是單價）
    time_t         created_at = 0;
    time_t         expires_at = 0;      // 到期自動下架時間（刊登後 7 天），到期退回道具／金額
    bool           has_enh    = false;  // 掛售的是「強化過的養成裝備」：整件實例託管在 enh（item_key 只記底子 key）
    MapleEnhItem   enh;
};
static const time_t AUCTION_EXPIRE_SECS = 7 * 86400; // 拍賣訂單有效期 7 天
inline std::map<uint64_t, AuctionListing> auction_listings;
inline std::atomic<uint64_t>              auction_counter{1};

// ─── 一夜狼人 ─────────────────────────────────────────────────────────────────

enum class ONWPhase {
    WAITING,
    NIGHT_WOLVES,
    NIGHT_SEER,
    NIGHT_ROBBER,
    NIGHT_TROUBLEMAKER,
    NIGHT_VILLAGE_IDIOT,
    NIGHT_WITCH,
    NIGHT_DRUNK,
    NIGHT_INSOMNIAC,
    DAY_DISCUSS,
    DAY_VOTE,
    GAME_OVER
};

struct ONWPlayer {
    dpp::snowflake uid;
    std::string    display_name;
    std::string    original_role;
    std::string    current_role;
    dpp::snowflake vote_target = 0;
};

struct ONWGame {
    uint64_t       id;
    dpp::snowflake channel_id;
    dpp::snowflake guild_id;
    dpp::snowflake host_id;
    dpp::snowflake lobby_msg_id = 0;
    dpp::snowflake vote_msg_id  = 0;
    ONWPhase       phase = ONWPhase::WAITING;

    std::vector<ONWPlayer>    players;
    std::array<std::string,3> center = {};

    // Role pool (host configures in lobby)
    std::map<std::string,int> role_counts;

    // Night state
    std::set<dpp::snowflake> wolves_confirmed; // 已確認的一般狼人
    bool           wolf_done         = false;
    bool           seer_done         = false;
    bool           robber_done       = false;
    dpp::snowflake tm_first          = 0;   // troublemaker first pick
    bool           troublemaker_done = false;
    bool           drunk_done        = false;
    bool           insomniac_done    = false;
    bool           alpha_done        = true;  // 頭狼行動完成（預設true；有頭狼+中央狼人牌時設false）
    bool           vi_done           = false;
    bool           witch_done        = false;
    bool           witch_peeked      = false; // 女巫已偷看，等待交換/略過
    int            witch_center      = -1;    // 女巫偷看的中央牌 index

    std::vector<std::string> night_log; // post-game recap
};

inline std::map<uint64_t, ONWGame>        onw_games;
inline std::map<dpp::snowflake, uint64_t> channel_onw_game;
inline std::atomic<uint64_t>              onw_counter{1};

// ─── 誰是臥底 ─────────────────────────────────────────────────────────────────

enum class UCPhase { WAITING, DESCRIBING, VOTING, VOTE_PK, GAME_OVER };

struct UCPlayer {
    dpp::snowflake uid;
    std::string    display_name;
    int            seat          = 0;
    bool           is_undercover = false;
    bool           is_blank      = false;  // white-board mode: no word
    bool           alive         = true;
};

struct UCGame {
    uint64_t       id           = 0;
    dpp::snowflake channel_id;
    dpp::snowflake guild_id;
    dpp::snowflake host_id;
    UCPhase        phase        = UCPhase::WAITING;

    std::vector<UCPlayer> players;
    std::string civilian_word;
    std::string undercover_word;  // empty in blank_mode

    bool blank_mode    = false;   // true = 白板模式, false = 臥底模式
    bool adult_allowed = false;   // 僅 !臥底 遊玩成人內容 才開啟
    std::string word_pool = "general";

    int round     = 1;
    std::vector<dpp::snowflake> seat_order;   // permanent order set in round 1
    std::vector<dpp::snowflake> speak_order;  // alive players for current round
    int speak_pos = 0;

    std::map<dpp::snowflake, std::string>     answers;   // uid → answer text for current round
    std::map<dpp::snowflake, dpp::snowflake> votes;
    std::vector<dpp::snowflake> pk_candidates;
    std::map<dpp::snowflake, dpp::snowflake> pk_votes;

    dpp::snowflake pending_elim = 0;  // player waiting to guess (0 = none)
    dpp::timer     guess_timer  = 0;  // 30-second guess countdown

    dpp::snowflake lobby_msg_id    = 0;
    dpp::snowflake describe_msg_id = 0;
    dpp::snowflake vote_msg_id     = 0;
    dpp::snowflake pk_msg_id       = 0;
};

struct UCStats {
    int civ_games = 0, civ_wins = 0;
    int spy_games = 0, spy_wins = 0;
};

inline std::map<uint64_t, UCGame>          uc_games;
inline std::map<dpp::snowflake, uint64_t>  channel_uc_game;
inline std::atomic<uint64_t>               uc_counter{1};
inline std::map<dpp::snowflake, UCStats>   uc_stats_data;

// ── 猜數字 ────────────────────────────────────────────────────────────────────
struct GuessGame {
    dpp::snowflake uid;
    dpp::snowflake channel_id;
    std::string    secret;
    int            attempts     = 0;
    static const int MAX_ATTEMPTS = 10;
    std::vector<std::pair<std::string, std::string>> history;
    dpp::snowflake msg_id       = 0;
    std::string    avatar_url;
    std::string    display_name;
    std::string    input_buf;
};

struct GuessStats {
    int games             = 0;
    int wins              = 0;
    int total_win_attempts = 0;  // sum of attempts for won games → avg = total_win_attempts/wins
};

inline std::map<dpp::snowflake, GuessGame> guess_games;
inline std::map<uint64_t, GuessStats>      guess_stats_data;

// ── 輪盤統計 ──────────────────────────────────────────────────────────────────
struct RouletteStats {
    int     wins   = 0;
    int     losses = 0;
    int64_t profit = 0;
    // 邊注（旁觀者下注）：另外記，不算進主賽勝負
    int     sb_wins   = 0;
    int     sb_losses = 0;
    int64_t sb_profit = 0;
};
inline std::map<dpp::snowflake, RouletteStats> roulette_stats_data;

// ── 輪盤賭 ────────────────────────────────────────────────────────────────────
struct RouletteSideBet {
    dpp::snowflake uid;
    std::string    display_name;
    std::string    bet_type;   // "p1"|"p2"|"odd"|"even"|"ch1"~"ch6"
    int64_t        amount = 0;
};

struct RouletteRoom {
    // ── 房間設定 ──
    dpp::snowflake channel_id;
    dpp::snowflake msg_id      = 0;
    dpp::snowflake p1_uid      = 0;
    std::string    p1_name, p1_avatar;
    dpp::snowflake p2_uid      = 0;
    std::string    p2_name, p2_avatar;
    dpp::snowflake invited_uid  = 0;  // 0 = 開放任何人加入
    std::string    invited_name;      // 邀請對象的顯示名稱
    int64_t        stake       = 0;
    std::vector<RouletteSideBet> side_bets;  // 旁觀者邊注（遊戲前下注）
    // ── 遊戲狀態 ──
    // 規則：每回合必須先射一槍，miss 後可繼續射或 PASS 給對方。
    //       射了第 5 發後不能繼續射第 6 發，只能 PASS。
    bool started         = false;
    int  bullet_chamber  = 0;  // 1-6，遊戲開始時決定（雙方不知）
    int  current_chamber = 1;  // 當前要射的發數
    int  active_player   = 1;  // 1=P1, 2=P2
    int  shots_this_turn = 0;  // 本回合已射幾槍（PASS 時歸零）
    int  shot5_shooter   = 0;  // 射了第 5 發的人（0=未到）
    bool game_over       = false;
    int  loser           = 0;  // 1=P1, 2=P2
    dpp::timer timer_id  = 0;  // 10分鐘自動解散
};

inline std::map<dpp::snowflake, RouletteRoom> roulette_rooms;

// ── 猜拳 ──────────────────────────────────────────────────────────────────────
struct RpsStats {
    int     wins   = 0;
    int     losses = 0;
    int64_t profit = 0;
};
inline std::map<dpp::snowflake, RpsStats> rps_stats_data;

struct RpsGame {
    dpp::snowflake host_uid   = 0;
    dpp::snowflake channel_id = 0;
    dpp::snowflake message_id = 0;
    int64_t        bet        = 0;
    bool           started    = false;
    bool           draw_state = false;
    std::map<dpp::snowflake, std::string> players;    // uid → display_name
    std::map<dpp::snowflake, std::string> avatars;    // uid → avatar_url
    std::map<dpp::snowflake, int>         choices;    // uid → 0=未選 1=石頭 2=剪刀 3=布
    std::map<dpp::snowflake, bool>        draw_votes; // uid → true=再來 false=離場
};
inline std::map<dpp::snowflake, RpsGame> rps_games; // key = channel_id

// 組隊遠征名單顯示用：每種寶珠固定的代表圖示（不論有沒有觸發都顯示，讓隊友知道彼此帶什麼寶珠）。
// raid.h（王團）跟 darkdragon.h（暗黑龍）共用同一份，避免兩邊各自維護出現不一致。
static inline std::string orb_baseline_icon(const std::string& orb_key) {
    if (orb_key == "EQ_K_UR")     return "🌟";
    if (orb_key == "EQ_K_SPEED")  return "🐺";
    if (orb_key == "EQ_K_ATHENA") return "💚";
    if (orb_key == "EQ_K_BEAR")   return "🐻";
    if (orb_key == "EQ_K_VIKING") return "⚔️";
    if (orb_key == "EQ_K_WARGOD") return "💢";
    if (orb_key == "EQ_K_LATUS")  return "🔶";
    if (orb_key == "EQ_K_LIFEGODDESS") return "💗";
    if (orb_key == "EQ_K_UR_TRUE")          return "⚖️";
    if (orb_key == "EQ_K_SPEED_TRUE")       return "🐺✨";
    if (orb_key == "EQ_K_VIKING_TRUE")      return "🪓";
    if (orb_key == "EQ_K_BEAR_TRUE")        return "🐻✨";
    if (orb_key == "EQ_K_LIFEGODDESS_TRUE") return "💗✨";
    return "";
}

// ─── 大廳公告（管理員可編輯，只保留最新一則）───────────────────────────────────
struct Announcement {
    std::string text;
    std::string updated_by; // 顯示名稱
    time_t      updated_at = 0;
};
inline Announcement g_announcement; // 用 data_mutex 保護，跟其他玩家資料一致

// ─── 簽到系統 ─────────────────────────────────────────────────────────────────
struct SignInSession {
    bool active = false;
    dpp::snowflake guild_id    = 0;
    dpp::snowflake channel_id  = 0;
    dpp::snowflake message_id  = 0;
    time_t deadline  = 0;       // Unix timestamp；0 = 無截止時間
    dpp::timer timer_id = 0;    // 截止時間自動結束 timer handle
    std::map<dpp::snowflake, std::string> signed_in;   // uid -> display_name
    std::map<dpp::snowflake, std::string> not_signed;  // uid -> display_name
    dpp::snowflake unsigned_role_id = 0;  // 「未簽到人員」身分組 id，0＝尚未建立
};
inline SignInSession g_signin;


// ─── 股票系統 ─────────────────────────────────────────────────────────────────

struct StockInfo {
    std::string key;          // "0050" | "tsmc" | "yageo" | "btc" | "mood"
    std::string name;         // 顯示名稱
    std::string ticker;       // Yahoo Finance 代號，"" = 不接 API（心情股）
    int64_t     price      = 0; // 目前價格（碼／股）
    int64_t     prev_close = 0; // 前一個交易日收盤價（四捨五入成碼）；心情股是手動調價前的價格
    double      real_price = 0; // Yahoo 的原始報價（含小數），只用來顯示與算漲跌幅，交易仍用整數 price
    double      real_prev  = 0; // Yahoo 的原始前收盤價（含小數）
    time_t      last_update = 0;
    bool        fetch_ok    = true; // 上次抓取是否成功（心情股恆為 true）
    int64_t     day_open_price = 0; // 當日開盤價，僅供有每日漲跌幅限制的手動股票使用（例如貓哥的心情）
    int64_t     day_number     = 0; // 上次更新對應的 UTC+8 day number，跨天時重置 day_open_price
};
inline std::map<std::string, StockInfo> stock_market;   // key -> 目前市場資訊
inline std::mutex                       stock_mutex;    // 保護 stock_market（跟 data_mutex 分開，避免跟遊戲邏輯互相卡）

struct StockHolding {
    int64_t shares   = 0;
    int64_t avg_cost = 0; // 平均成本（碼／股），賣出時算損益用
};
inline std::map<dpp::snowflake, std::map<std::string, StockHolding>> player_stocks; // uid -> key -> holding（用 data_mutex 保護，跟其他玩家資料一致）

// 股票的靜態定義（純資料，跟抓價/UI邏輯分開放，讓 adventure.h 的背包特殊分頁也能直接引用）
struct StockDef {
    std::string key, name, ticker, emoji, desc;
    int         item_id = 0;
    std::string controller_uid = ""; // 手動股票專用：可調整價格的使用者ID字串。空="" 代表使用 cfg.notify_user_id（機器人擁有者）
    int         daily_cap_pct  = 0;  // 手動股票專用：單日最大漲跌幅百分比，0=無限制
};
static const std::vector<StockDef> STOCK_DEFS = {
    // ── 第一頁前三個：心情股（手動，無API）────────────────────────────────────
    {"stock_mood",  "LeeShoW的心情",      "",        "😶", "價格全憑 LeeShoW 心情決定，僅供娛樂。", 98005}, // ticker="" 代表不接 API，價格由管理員手動調整
    {"stock_catbro","貓哥的心情（已下市）",      "",        "😶", "已下市，持股已依下市時市值的一半退還為籌碼。", 98011,
        "604244623124070423", 5}, // ticker="" 不接API；只有這個使用者能調整；單日漲跌幅限制5%
    {"stock_purse", "皮包的心情（已下市）",      "",        "😶", "已下市，持股已依下市時市值的一半退還為籌碼。", 98012,
        "353567910285017090", 5}, // ticker="" 不接API；只有這個使用者能調整；單日漲跌幅限制5%
    {"stock_0050",  "元大台灣50 (0050)", "0050.TW", "📈", "追蹤台灣市值前50大企業的ETF，波動較穩健。", 98001},
    {"stock_tsmc",  "台積電 (2330)",      "2330.TW", "🏭", "台灣護國神山，全球晶圓代工龍頭。", 98002},
    // ── 第二頁 ───────────────────────────────────────────────────────────────
    {"stock_yageo", "國巨 (2327)",        "2327.TW", "🔧", "被動元件大廠，波動較大。", 98003},
    {"stock_btc",   "比特幣",             "BTC-USD", "₿",  "去中心化加密貨幣，價格波動劇烈。", 98004},
    {"stock_nvda",  "NVIDIA",         "NVDA",    "🖥️", "AI晶片霸主，近年漲幅驚人，波動劇烈。", 98007},
    {"stock_mstr",  "MicroStrategy",  "MSTR",    "💾", "全倉押比特幣的公司，波動比 BTC 還激烈。", 98008},
    {"stock_ntdo",  "任天堂",          "7974.T",  "🎮", "日本遊戲巨頭，Switch 系列創造者（日圓計價）。", 98009},
};
static const StockDef* find_stock_def(const std::string& key) {
    for (auto& d : STOCK_DEFS) if (d.key == key) return &d;
    return nullptr;
}
static const StockDef* find_stock_def_by_id(int id) {
    if (!id) return nullptr;
    for (auto& d : STOCK_DEFS) if (d.item_id == id) return &d;
    return nullptr;
}

// V2 helper：把文字（與可選縮圖）包成一個 section，再加入 container
// 若 thumb_url 為空，退化成純 text_display（不使用 section）
static inline dpp::component v2_section(const std::string& text, const std::string& thumb_url = "") {
    if (thumb_url.empty())
        return dpp::component().set_type(dpp::cot_text_display).set_content(text);
    return dpp::component().set_type(dpp::cot_section)
        .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text))
        .set_accessory(dpp::component().set_type(dpp::cot_thumbnail).set_thumbnail(thumb_url));
}

// ─── 本地圖片附件（寵物/怪物/王圖）─────────────────────────────────────────────
// 圖片都放在 assets/ 底下（build 時會自動複製到執行檔旁邊，見 CMakeLists.txt），
// 不再使用會過期的 Discord CDN 連結。讀一次後快取 bytes，同一張圖之後不用重讀檔。
inline const std::string& local_asset_bytes(const std::string& rel_path) {
    static std::mutex m;
    static std::map<std::string, std::string> cache;
    std::lock_guard<std::mutex> lk(m);
    auto it = cache.find(rel_path);
    if (it != cache.end()) return it->second;
    std::string bytes;
    std::ifstream f(rel_path, std::ios::binary);
    if (f.is_open()) { std::ostringstream oss; oss << f.rdbuf(); bytes = oss.str(); }
    return cache.emplace(rel_path, std::move(bytes)).first->second;
}

// 把本地圖片掛到訊息的附件上，回傳可以塞進 embed/thumbnail 的 attachment:// URL；
// 檔案讀不到就回傳空字串（呼叫端這時不該設定縮圖）。
inline std::string attach_local_image(dpp::message& msg, const std::string& rel_path) {
    if (rel_path.empty()) return "";
    const std::string& bytes = local_asset_bytes(rel_path);
    if (bytes.empty()) return "";
    std::string fname = rel_path;
    size_t slash = fname.find_last_of("/\\");
    if (slash != std::string::npos) fname = fname.substr(slash + 1);
    msg.add_file(fname, bytes, "image/png");
    return "attachment://" + fname;
}

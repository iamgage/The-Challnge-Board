#include "UI/BoardView.hpp"

#include <algorithm>
#include <array>
#include <ctime>
#include <set>

#include "Api.hpp"
#include "Config.hpp"
#include "Maps.hpp"
#include "Pictures.hpp"
#include "Playlists.hpp"
#include "Session.hpp"
#include "UI/Helpers.hpp"
#include "main.hpp"

#include "bsml/shared/BSML-Lite/Creation/Buttons.hpp"
#include "bsml/shared/BSML-Lite/Creation/Layout.hpp"
#include "bsml/shared/BSML-Lite/Creation/Settings.hpp"
#include "bsml/shared/BSML/Components/ModalView.hpp"
#include "bsml/shared/Helpers/creation.hpp"
#include "bsml/shared/Helpers/utilities.hpp"

#include "GlobalNamespace/BeatmapCharacteristicSO.hpp"
#include "GlobalNamespace/BeatmapDifficulty.hpp"
#include "HMUI/InputFieldView.hpp"
#include "TMPro/FontStyles.hpp"
#include "UnityEngine/Application.hpp"
#include "UnityEngine/GameObject.hpp"

DEFINE_TYPE(ChallengeBoard, BoardView);

using namespace UnityEngine;
using namespace Board;
using namespace Board::UI;

namespace {
    enum class Tab { Board, Players, Next, Lists };

    constexpr int RowsPerPage = 10, PlayersPerPage = 9, PicksPerPage = 3, ListsPerPage = 6, PageNumbers = 5, CatSlots = 7, GuildRows = 10; // the last row is kept for your own score
    constexpr size_t MaxSkipped = 300;
    constexpr float W = 88;
    constexpr char const* More = "more";
    char const* const Diffs[] = {"Easy", "Normal", "Hard", "Expert", "ExpertPlus"};

    struct Row {
        RectTransform* root = nullptr;
        BSML::Backgroundable* back = nullptr;
        HMUI::CurvedTextMeshPro *rank = nullptr, *extra = nullptr, *acc = nullptr;
        HMUI::ImageView *face = nullptr, *badge = nullptr;
        BSML::ClickableText* name = nullptr;
        std::optional<Api::Score> score;
        std::optional<Api::Player> player;
    };
    struct PickRow {
        RectTransform* root = nullptr;
        HMUI::ImageView *cover = nullptr, *badge = nullptr;
        HMUI::CurvedTextMeshPro *name = nullptr, *about = nullptr, *why = nullptr, *chance = nullptr;
        BSML::ClickableText* skip = nullptr;
        UnityEngine::UI::Button* get = nullptr;
        std::optional<Api::Pick> pick;
    };
    struct ListRow {
        RectTransform* root = nullptr;
        BSML::Backgroundable* back = nullptr;
        HMUI::ImageView* badge = nullptr;
        HMUI::CurvedTextMeshPro *name = nullptr, *count = nullptr;
        UnityEngine::UI::Button *all = nullptr, *unpassed = nullptr;
        std::optional<Api::Level> level;
    };
    struct LinkSlot { BSML::ClickableText* text = nullptr; std::string id; int page = 0; };
    struct GuildSlot { RectTransform* root = nullptr; HMUI::ImageView* logo = nullptr; BSML::ClickableText* text = nullptr; int id = 0; };
    struct Key { std::string hash, mode, diff; bool operator==(Key const&) const = default; };

    // Everything on the screen. Made again when the game restarts its menu.
    struct Widgets {
        bool built = false;
        BSML::Backgroundable* bar = nullptr;
        HMUI::ImageView *face = nullptr, *badge = nullptr, *mapBadge = nullptr, *guildLogo = nullptr, *strip = nullptr;
        HMUI::CurvedTextMeshPro *you = nullptr, *youSub = nullptr, *map = nullptr, *mapSub = nullptr, *status = nullptr;
        BSML::ClickableText *tabs[4] = {}, *prev = nullptr, *more = nullptr, *guild = nullptr, *side = nullptr, *refresh = nullptr;
        RectTransform *board = nullptr, *next = nullptr, *lists = nullptr, *filters = nullptr;
        std::array<LinkSlot, PageNumbers> pages;
        std::array<LinkSlot, CatSlots> cats;
        std::array<Row, RowsPerPage + 1> rows;
        std::array<PickRow, PicksPerPage> picks;
        std::array<ListRow, ListsPerPage> listRows;
        std::array<GuildSlot, GuildRows> guilds;

        BSML::ModalView *detail = nullptr, *guildMenu = nullptr, *account = nullptr;
        HMUI::ImageView *dFace = nullptr, *dBadge = nullptr;
        HMUI::CurvedTextMeshPro *dName = nullptr, *dSub = nullptr, *dLines = nullptr, *aWho = nullptr, *aSay = nullptr;
        UnityEngine::UI::Button* dReplay = nullptr;
        HMUI::InputFieldView* aInput = nullptr;
        int openId = 0;
        std::string openReplay;
    } ui;
    SafePtrUnity<ChallengeBoard::BoardView> view;

    // What it shows. Kept when the menu restarts.
    Tab tab = Tab::Board;
    int serial = 0, page = 1, playerPage = 1, pickPage = 0, listPage = 0, catPage = 0, playerSeen = -1;
    std::optional<Key> key;
    std::optional<Api::MapBoard> data;
    std::optional<Api::Players> players;
    std::optional<Api::Levels> levels;
    std::optional<Api::Picks> picks;
    std::pair<int, int> picksFor;
    std::string cat, note = "Pick a custom map to see its board", say, progress; // note takes the place of the list, say is shown above it
    bool dry = false, savingList = false, jumping = false, loading = false;
    std::set<int> getting;

    void Load(bool seekMe = false, bool more = false);
    void Render();

    bool Alive() { return ui.built && view; }
    bool Shown() { return Alive() && view->get_isActivated(); }

    std::string GuildName() { return Session::Guild().small.empty() ? "this guild" : Session::Guild().small; }
    std::string CatName() {
        for (auto const& c : Session::Guild().cats)
            if (c.id == cat)
                return c.name;
        return "";
    }

    std::vector<Api::Level> LevelsShown() {
        std::vector<Api::Level> list;
        if (levels) {
            auto own = levels->catLevels.find(cat);
            if (cat.empty())
                list = levels->levels;
            else if (own != levels->catLevels.end())
                list = own->second;
        }
        std::erase_if(list, [](auto const& l) { return l.total <= 0; });
        return list;
    }

    std::vector<Api::Pick> Visible() {
        std::vector<Api::Pick> list;
        if (picks)
            for (auto const& p : picks->picks)
                if (std::find(config.skipped.begin(), config.skipped.end(), p.id) == config.skipped.end())
                    list.push_back(p);
        return list;
    }

    // ---------- loading ----------

    void Done(int now, std::string text = "") {
        if (now != serial)
            return;
        loading = false;
        note = text;
        Render();
    }

    void LoadPicks(int now, bool more) {
        auto const& me = Session::Player();
        if (!me) {
            Done(now, Session::Problem().empty() ? "Finding your account" : Session::Problem());
            return;
        }
        auto fill = [now, more, id = me->id]() {
            int had = (int) Visible().size();
            if (!more && (had >= PicksPerPage || dry)) {
                Done(now, had ? "" : "No picks here right now");
                return;
            }
            auto skip = config.skipped;
            for (auto const& p : picks->picks)
                skip.push_back(p.id);
            Api::GetPicks(config.guild, id, cat, skip, [now, more, had](std::optional<Api::Picks> extra, std::string error) {
                if (now != serial)
                    return;
                if (!extra) {
                    Done(now, error);
                    return;
                }
                int fresh = 0;
                for (auto const& p : extra->picks)
                    if (std::none_of(picks->picks.begin(), picks->picks.end(), [&](auto const& k) { return k.id == p.id; })) {
                        picks->picks.push_back(p);
                        fresh++;
                    }
                dry = fresh == 0;
                if (more && !dry) {
                    pickPage = had / PicksPerPage;
                    say = std::to_string(fresh) + " more maps";
                } else if (more) {
                    say = "That is every map near your level for now";
                }
                Done(now, Visible().empty() ? "No picks here right now" : "");
            });
        };
        std::pair<int, int> with{me->passes, me->lvl};
        if (picks && picksFor == with) { // a new pass changes what is worth playing
            fill();
            return;
        }
        Api::GetPicks(config.guild, me->id, cat, {}, [now, with, fill](std::optional<Api::Picks> list, std::string error) {
            if (now != serial)
                return;
            if (!list) {
                Done(now, error);
                return;
            }
            picks = std::move(list);
            picksFor = with;
            dry = false;
            fill();
        });
    }

    void LoadTab(int now, bool more) {
        switch (tab) {
            case Tab::Board:
                if (!key)
                    Done(now, "Pick a custom map to see its board");
                else if (!data->ranked)
                    Done(now, data->others.empty() ? "This map is not ranked in " + GuildName()
                                                   : "Not in " + GuildName() + ", but it is Lvl " + std::to_string(data->others[0].lvl) + " in " + data->others[0].small);
                else
                    Done(now, data->rows.empty() ? "No passes yet. Be the first!" : "");
                break;
            case Tab::Players:
                Api::GetPlayers(config.guild, cat, playerPage, PlayersPerPage, [now](std::optional<Api::Players> list, std::string error) {
                    if (now != serial)
                        return;
                    if (list)
                        players = std::move(list);
                    Done(now, !error.empty() ? error : players->rows.empty() ? "No players here yet" : "");
                });
                break;
            case Tab::Lists:
                Session::Refresh(false, [now]() { Done(now, LevelsShown().empty() ? "No playlists here" : ""); });
                break;
            case Tab::Next:
                Session::Refresh(false, [now, more]() {
                    if (now == serial)
                        LoadPicks(now, more);
                });
                break;
        }
    }

    void LoadMap(int now, bool seekMe, bool more) {
        // the bar at the top always describes the chosen map, whichever tab is open
        if (!key || (tab != Tab::Board && data)) {
            LoadTab(now, more);
            return;
        }
        Api::GetMap(config.guild, key->hash, key->mode, key->diff, page, Session::Id(), [now, seekMe, more](std::optional<Api::MapBoard> board, std::string error) {
            if (now != serial)
                return;
            if (!board) {
                if (tab == Tab::Board)
                    Done(now, error);
                else
                    LoadTab(now, more);
                return;
            }
            data = std::move(board);
            // scores waiting for review are listed without a rank, which can push yours one page on
            if (seekMe && data->mine && page < data->pages && std::none_of(data->rows.begin(), data->rows.end(), [](auto const& r) { return r.id == data->mine->id; })) {
                page++;
                LoadMap(now, false, more);
                return;
            }
            LoadTab(now, more);
        });
    }

    void Load(bool seekMe, bool more) {
        int now = ++serial;
        playerSeen = Session::Id();
        loading = true;
        note = more ? "Finding more maps" : "Loading";
        say.clear();
        Render();
        if (levels && levels->guild == config.guild) {
            LoadMap(now, seekMe, more);
            return;
        }
        Api::GetLevels(config.guild, [now, seekMe, more](std::optional<Api::Levels> list, std::string error) {
            if (now != serial)
                return;
            if (!list) {
                Done(now, error);
                return;
            }
            levels = std::move(list);
            if (config.guild != levels->guild) { // the board falls back to the first guild when one is gone
                config.guild = levels->guild;
                config.Save();
            }
            for (auto const& g : levels->guilds)
                if (g.id == levels->guild)
                    Session::Guild() = g;
            LoadMap(now, seekMe, more);
        });
    }

    // ---------- drawing ----------

    void RowBase(Row& row, int id, int level, bool mine) {
        On(row.root, true);
        auto accent = Session::Accent();
        Paint(row.back, mine ? Mix(Color(0, 0, 0, 1), accent, 0.45f) : Color(0.04f, 0.04f, 0.06f, 1), mine ? 0.9f : 0.65f);
        Pictures::Show(row.face, Pictures::Face(id), 0.5f);
        Pictures::Show(row.badge, Pictures::Badge(level), config.guild == 1 ? 0 : 0.16f);
        row.extra->set_color(mine ? Soft : Muted);
    }

    void ShowScore(Row& row, Api::Score const& s, bool mine) {
        row.score = s;
        row.player.reset();
        RowBase(row, s.id, s.lvl, mine);
        bool pass = s.status == "pass";
        Put(row.rank, pass && s.rank > 0 ? std::to_string(s.rank) : "-");
        Put(row.name, Plain(Short(s.name, s.cheese || !pass ? 17 : 24)) + (s.cheese ? " <size=75%><color=#ffb454>cheesed</color></size>" : s.status == "pending" ? " <size=75%>in review</size>" : pass ? "" : " <size=75%>no pass</size>"));
        Tint(row.name, pass || mine ? White : Muted);
        Put(row.extra, (s.mods.empty() ? "" : Plain(s.mods) + "  ") + (s.fc ? "<color=#ffd75e>FC</color>" : std::to_string(s.miss) + " miss"));
        Put(row.acc, s.acc ? Fixed(*s.acc, 2) + "%" : Number(s.score));
    }

    void ShowPlayer(Row& row, Api::Player const& p, bool mine) {
        row.score.reset();
        row.player = p;
        RowBase(row, p.id, p.lvl, mine);
        Put(row.rank, std::to_string(p.rank));
        Put(row.name, Plain(Short(p.name, 24)));
        Tint(row.name, White);
        Put(row.extra, Number(p.passes) + " passes");
        Put(row.acc, Number(p.points));
    }

    bool Placed(std::optional<Api::Player> const& me) { return me && !me->est && me->lvl > 0; }

    std::pair<int, int> DrawBoard() {
        auto const& me = Session::Player();
        static std::vector<Api::Score> const none;
        auto const& scores = data ? data->rows : none;
        auto mine = data ? data->mine : std::nullopt;
        for (int i = 0; i < RowsPerPage; i++) {
            if (i < (int) scores.size())
                ShowScore(ui.rows[i], scores[i], me && scores[i].id == me->id);
            else
                On(ui.rows[i].root, false);
        }
        auto& last = ui.rows[RowsPerPage];
        if (mine && std::none_of(scores.begin(), scores.end(), [&](auto const& s) { return s.id == mine->id; }))
            ShowScore(last, *mine, true);
        else
            On(last.root, false);
        std::string you = !me ? "" : me->est ? ", you are not in " + GuildName() + " yet" : !mine ? ", you have not passed it"
            : mine->status == "pass" && mine->rank > 0 ? ", you are #" + std::to_string(mine->rank) : mine->status == "pending" ? ", yours is in review" : ", yours did not count as a pass";
        Put(ui.status, note.empty() ? Number(data ? data->total : 0) + " players" + you : note);
        return {data ? data->page : 1, data ? data->pages : 1};
    }

    std::pair<int, int> DrawPlayers() {
        auto const& me = Session::Player();
        static std::vector<Api::Player> const none;
        auto const& list = players ? players->rows : none;
        for (int i = 0; i < RowsPerPage; i++) {
            if (i < (int) list.size() && i < PlayersPerPage)
                ShowPlayer(ui.rows[i], list[i], me && list[i].id == me->id);
            else
                On(ui.rows[i].root, false);
        }
        On(ui.rows[RowsPerPage].root, false);
        if (note.empty() && cat.empty() && Placed(me) && std::none_of(list.begin(), list.end(), [&](auto const& p) { return p.id == me->id; }))
            ShowPlayer(ui.rows[PlayersPerPage], *me, true);
        Put(ui.status, note.empty() ? Number(players ? players->total : 0) + " players by level" : note);
        return {players ? players->page : 1, players ? players->pages : 1};
    }

    std::pair<int, int> DrawPicks() {
        auto all = Visible();
        int count = std::max(1, ((int) all.size() + PicksPerPage - 1) / PicksPerPage);
        pickPage = std::clamp(pickPage, 0, count - 1);
        for (int i = 0; i < PicksPerPage; i++) {
            auto& row = ui.picks[i];
            int at = pickPage * PicksPerPage + i;
            bool on = note.empty() && at < (int) all.size();
            On(row.root, on);
            if (!on)
                continue;
            auto const& p = all[at];
            row.pick = p;
            Pictures::Show(row.cover, Pictures::Cover(p.hash), 0.12f);
            Pictures::Show(row.badge, Pictures::Badge(p.lvl), config.guild == 1 ? 0 : 0.16f);
            std::string cats;
            for (auto const& c : p.cats)
                cats += (cats.empty() ? "" : "/") + c;
            Put(row.name, Plain(Short(p.name, 36)));
            Put(row.about, (p.diff == "ExpertPlus" ? "Expert+" : p.diff) + ", " + cats + ", by " + Plain(Short(p.mapper, 26)));
            Put(row.why, Plain(p.why));
            Put(row.chance, "~" + std::to_string(p.chance) + "%");
            bool busy = getting.contains(p.id);
            row.get->set_interactable(!busy);
            BSML::Lite::SetButtonText(row.get, busy ? "Getting" : Maps::Has(p.hash) ? "Go to map" : "Get map");
        }
        auto summary = picks ? picks->summary : "";
        if (auto end = summary.find(". "); end != std::string::npos)
            summary.resize(end + 1);
        Put(ui.status, !note.empty() ? note : Plain(Short(say.empty() ? summary : say, 60)));
        return {pickPage + 1, count};
    }

    std::pair<int, int> DrawLists() {
        auto all = LevelsShown();
        auto const& me = Session::Player();
        int level = me ? me->lvl : 0, next = -1;
        for (int i = 0; i < (int) all.size() && next < 0; i++)
            if (all[i].order > level)
                next = i;
        int count = std::max(1, ((int) all.size() + ListsPerPage - 1) / ListsPerPage);
        if (listPage == 0 && me && !all.empty())
            listPage = std::max(0, next) / ListsPerPage + 1; // open where you are
        int now = std::clamp(listPage, 1, count);
        auto accent = Session::Accent();
        for (int i = 0; i < ListsPerPage; i++) {
            auto& row = ui.listRows[i];
            int at = (now - 1) * ListsPerPage + i;
            bool on = note.empty() && at < (int) all.size();
            On(row.root, on);
            if (!on)
                continue;
            auto const& l = all[at];
            row.level = l;
            bool yours = cat.empty() && me && at == next;
            Paint(row.back, yours ? Mix(Color(0, 0, 0, 1), accent, 0.45f) : Color(0.04f, 0.04f, 0.06f, 1), yours ? 0.9f : 0.65f);
            Pictures::Show(row.badge, Pictures::Badge(l.order), config.guild == 1 ? 0 : 0.16f);
            Put(row.name, Plain(l.name) + (yours ? " <size=75%>your next</size>" : ""));
            Put(row.count, Number(l.total) + " maps");
            row.count->set_color(yours ? Soft : Muted);
            row.all->set_interactable(!savingList);
            row.unpassed->set_interactable(!savingList);
            On(row.unpassed, me && !me->est);
            BSML::Lite::SetButtonText(row.all, Playlists::Has(GuildName(), CatName(), l, false) ? "Update all" : "Get all");
            BSML::Lite::SetButtonText(row.unpassed, Playlists::Has(GuildName(), CatName(), l, true) ? "Update unpassed" : "Get unpassed");
        }
        Put(ui.status, !note.empty() ? note : !progress.empty() ? progress : !say.empty() ? Plain(say) : (cat.empty() ? "" : Plain(CatName()) + ", ") + std::to_string(all.size()) + " levels");
        return {now, count};
    }

    void DrawBar() {
        auto accent = Session::Accent();
        // a dark version of the level colour, so white text is readable on all of them
        Paint(ui.bar, Mix(Color(0.03f, 0.03f, 0.05f, 1), accent, 0.38f), 0.95f);
        ui.strip->set_color(accent);
        auto const& p = Session::Player();
        Pictures::Show(ui.face, p ? Pictures::Face(p->id) : "", 0.5f);
        Pictures::Show(ui.badge, p ? Pictures::Badge(p->lvl) : "", config.guild == 1 ? 0 : 0.16f);
        Put(ui.you, p ? Plain(Short(p->name, 20)) : "The Challenge Board");
        auto lvl = p ? std::to_string(p->lvl) : "";
        Put(ui.youSub, !p ? (!Session::Problem().empty() ? Session::Problem() : Session::Id() > 0 ? "Loading" : "Finding your account")
            : p->est ? (p->passes > 0 ? "About Lvl " + lvl + ", " : "") + "not in " + GuildName() + " yet"
            : Session::LevelUp() ? "<b>Level up! You are now Lvl " + lvl + "</b>"
            : p->next.empty() ? "#" + std::to_string(p->rank) + ", top level reached" : "#" + std::to_string(p->rank) + ", one pass from " + Plain(p->next));
        auto map = data ? data->map : std::nullopt;
        Pictures::Show(ui.mapBadge, map ? Pictures::Badge(map->lvl) : "", config.guild == 1 ? 0 : 0.16f);
        std::string cats;
        if (map)
            for (auto const& c : map->cats)
                cats += (cats.empty() ? "" : ", ") + c;
        Put(ui.map, map ? cats : data ? "Not ranked" : "");
        Put(ui.mapSub, !map ? "" : map->minAcc > 0 ? "Pass at " + Fixed(map->minAcc, map->minAcc == (int) map->minAcc ? 0 : 1) + "%" + (map->review ? ", reviewed" : "") : map->review ? "Passes are reviewed" : "");
    }

    void DrawFilters(Color accent) {
        std::vector<Api::Cat> all{{"", "All"}};
        auto const& own = Session::Guild().cats;
        if ((int) own.size() + 1 > CatSlots) { // some guilds have more categories than fit, so the last slot turns to the rest
            int each = CatSlots - 2, turns = ((int) own.size() + each - 1) / each;
            catPage %= turns;
            for (int i = catPage * each; i < (int) own.size() && i < (catPage + 1) * each; i++)
                all.push_back(own[i]);
            all.push_back({More, "More >"});
        } else {
            all.insert(all.end(), own.begin(), own.end());
        }
        for (int i = 0; i < CatSlots; i++) {
            auto& slot = ui.cats[i];
            bool on = i < (int) all.size(), picked = on && all[i].id == cat;
            On(slot.text, on);
            if (!on)
                continue;
            slot.id = all[i].id;
            auto name = Plain(Short(all[i].name, 11));
            Put(slot.text, picked ? "<b>" + name + "</b>" : name);
            Tint(slot.text, picked ? accent : Muted);
        }
    }

    void Render() {
        if (!Alive())
            return;
        auto accent = Readable(Session::Accent());
        DrawBar();
        On(ui.board, tab == Tab::Board || tab == Tab::Players);
        ui.board->set_anchoredPosition({0, tab == Tab::Players ? -23.6f : -19.4f}); // the filters need a line of their own
        On(ui.next, tab == Tab::Next);
        On(ui.lists, tab == Tab::Lists);
        On(ui.filters, tab != Tab::Board);
        for (int i = 0; i < 4; i++) {
            bool on = i == (int) tab;
            Tint(ui.tabs[i], on ? accent : Muted);
            ui.tabs[i]->set_fontStyle(on ? TMPro::FontStyles::Bold : TMPro::FontStyles::Normal);
        }
        DrawFilters(accent);
        Pictures::Show(ui.guildLogo, Session::Guild().id ? Pictures::Logo(Session::Guild().id) : "", 0.16f);
        Put(ui.guild, "<b>" + Plain(Session::Guild().small) + "</b>" + (levels && levels->guilds.size() > 1 ? " >" : ""));
        Tint(ui.guild, accent);
        Put(ui.refresh, tab == Tab::Next ? "More maps" : "Refresh");
        Tint(ui.refresh, tab == Tab::Next ? accent : Muted);
        auto shown = LevelsShown();
        Put(ui.side, tab == Tab::Next ? "Undo skip" : tab == Tab::Lists ? "<b>Get all " + std::to_string(shown.size()) + "</b>" : "Find me");
        Tint(ui.side, tab != Tab::Lists ? Muted : savingList ? Dim : accent);

        auto [now, count] = tab == Tab::Board ? DrawBoard() : tab == Tab::Players ? DrawPlayers() : tab == Tab::Lists ? DrawLists() : DrawPicks();
        ui.status->set_color(note.empty() ? Soft : White);
        int from = std::max(1, std::min(now - PageNumbers / 2, count - PageNumbers + 1));
        for (int i = 0; i < PageNumbers; i++) {
            int number = from + i;
            auto& slot = ui.pages[i];
            On(slot.text, count > 1 && number <= count);
            slot.page = number;
            Put(slot.text, number == now ? "<b>" + std::to_string(number) + "</b>" : std::to_string(number));
            Tint(slot.text, number == now ? accent : Muted);
        }
        Tint(ui.prev, now > 1 ? White : Dim);
        Tint(ui.more, now < count ? White : Dim);
        auto const& me = Session::Player();
        On(ui.side, tab == Tab::Board ? data && data->mine && data->mine->rank > 0 : tab == Tab::Players ? cat.empty() && Placed(me)
            : tab == Tab::Next ? !config.skipped.empty() : note.empty() && shown.size() > 1);
    }

    // ---------- buttons ----------

    void GoPage(int to) {
        switch (tab) {
            case Tab::Next:
                pickPage = to - 1; // drawing keeps it in range
                Render();
                return;
            case Tab::Lists:
                listPage = std::clamp(to, 1, std::max(1, ((int) LevelsShown().size() + ListsPerPage - 1) / ListsPerPage));
                Render();
                return;
            case Tab::Players:
                if (to < 1 || to > (players ? players->pages : 1))
                    return;
                playerPage = to;
                break;
            case Tab::Board:
                if (to < 1 || to > (data ? data->pages : 1))
                    return;
                page = to;
                break;
        }
        Load();
    }
    void Turn(int by) { GoPage(by + (tab == Tab::Next ? pickPage + 1 : tab == Tab::Players ? (players ? players->page : 1) : tab == Tab::Lists ? std::max(1, listPage) : data ? data->page : 1)); }

    void Switch(Tab to) {
        if (tab == to)
            return;
        tab = to;
        Load();
    }

    void PickCat(std::string id) {
        if (id == More) {
            catPage++;
            Render();
            return;
        }
        if (cat == id)
            return;
        cat = id;
        playerPage = 1;
        pickPage = listPage = 0;
        picks.reset();
        Load();
    }

    void PickGuild(int id) {
        ui.guildMenu->Hide();
        if (id == config.guild || !levels)
            return;
        for (auto const& g : levels->guilds) {
            if (g.id != id)
                continue;
            config.guild = id;
            config.Save();
            cat.clear();
            data.reset();
            players.reset();
            picks.reset();
            page = playerPage = 1;
            pickPage = listPage = catPage = 0;
            Session::SwitchGuild(Api::Guild(g));
            Load();
            return;
        }
    }

    void OpenGuilds() {
        if (!levels || levels->guilds.size() < 2)
            return;
        auto accent = Readable(Session::Accent());
        for (int i = 0; i < GuildRows; i++) {
            auto& slot = ui.guilds[i];
            bool on = i < (int) levels->guilds.size();
            On(slot.root, on);
            if (!on)
                continue;
            auto const& g = levels->guilds[i];
            slot.id = g.id;
            Pictures::Show(slot.logo, Pictures::Logo(g.id), 0.16f);
            Put(slot.text, g.id == config.guild ? "<b>" + Plain(g.name) + "</b>" : Plain(g.name));
            Tint(slot.text, g.id == config.guild ? accent : White);
        }
        ui.guildMenu->Show();
    }

    void SavePlaylist(Api::Level level, bool unpassed) {
        if (savingList)
            return;
        savingList = true;
        say = "Getting " + level.name;
        Render();
        Playlists::Save(config.guild, GuildName(), CatName(), level, unpassed ? Session::Id() : 0, [](std::string told) {
            savingList = false;
            if (tab == Tab::Lists)
                say = told;
            Render();
        });
    }

    void SaveAll() {
        auto all = LevelsShown();
        if (savingList || all.empty())
            return;
        savingList = true;
        int guild = config.guild, count = (int) all.size();
        Playlists::SaveAll(guild, GuildName(), CatName(), all,
            [guild, count](int at) {
                progress = "Getting " + std::to_string(at) + " of " + std::to_string(count);
                if (tab == Tab::Lists)
                    Render();
                return config.guild == guild; // stops if you switch guild
            },
            [guild, from = cat](std::string told) {
                savingList = false;
                progress.clear();
                if (tab == Tab::Lists && config.guild == guild && cat == from)
                    say = told;
                Render();
            });
    }

    void Skip(Api::Pick const& pick) {
        auto& ids = config.skipped;
        std::erase(ids, pick.id);
        ids.push_back(pick.id);
        if (ids.size() > MaxSkipped)
            ids.erase(ids.begin(), ids.end() - MaxSkipped);
        config.Save();
        if (Visible().size() < PicksPerPage && !dry)
            Load();
        say = "Skipped " + Short(pick.name, 28);
        Render();
    }

    void UndoSkip() {
        if (config.skipped.empty())
            return;
        int id = config.skipped.back();
        config.skipped.pop_back();
        config.Save();
        auto all = Visible();
        auto back = std::find_if(all.begin(), all.end(), [&](auto const& p) { return p.id == id; });
        say = back == all.end() ? "Your last skipped map can be picked again" : "Brought back " + Short(back->name, 28);
        if (back != all.end()) {
            if (!loading)
                note.clear();
            pickPage = (int) (back - all.begin()) / PicksPerPage;
        }
        Render();
    }

    void Side() {
        if (tab == Tab::Next) {
            UndoSkip();
            return;
        }
        if (tab == Tab::Lists) {
            SaveAll();
            return;
        }
        auto const& me = Session::Player();
        if (tab == Tab::Players)
            playerPage = std::max(1, ((me ? me->rank : 1) + PlayersPerPage - 1) / PlayersPerPage);
        else
            page = std::max(1, ((data && data->mine ? data->mine->rank : 1) + RowsPerPage - 1) / RowsPerPage);
        Load(true);
    }

    void RefreshPressed() {
        if (tab == Tab::Next) {
            // after an error there may be no list yet, so this also works as try again
            if (!loading)
                Load(false, picks && (note.empty() || dry));
            return;
        }
        Session::Refresh(true);
        Load();
    }

    void PressPick(Api::Pick pick) {
        if (!Maps::Ready()) {
            say = "The game is still loading your songs. Try again in a moment.";
            Render();
            return;
        }
        if (Maps::Has(pick.hash)) {
            if (jumping)
                return;
            jumping = true;
            Maps::Open(pick, [](bool ok, std::string problem) {
                jumping = false;
                if (ok) {
                    Switch(Tab::Board);
                } else if (!problem.empty()) {
                    say = problem;
                    Render();
                }
            });
            return;
        }
        if (!getting.insert(pick.id).second)
            return;
        Render();
        Maps::Install(pick, [pick](bool ok, std::string problem) {
            getting.erase(pick.id);
            if (tab == Tab::Next)
                say = ok ? "Downloaded " + Short(pick.name, 28) + ". Press Go to map." : problem;
            Render();
        });
    }

    void Browse(std::string const& url) {
        ui.detail->Hide();
        Application::OpenURL(url);
    }

    void Open(Row const& row) {
        if (!row.score && !row.player)
            return;
        bool isScore = row.score.has_value();
        ui.openId = isScore ? row.score->id : row.player->id;
        ui.openReplay = isScore ? row.score->bl : "";
        Pictures::Show(ui.dFace, Pictures::Face(ui.openId), 0.5f);
        Pictures::Show(ui.dBadge, Pictures::Badge(isScore ? row.score->lvl : row.player->lvl), config.guild == 1 ? 0 : 0.16f);
        On(ui.dReplay, !ui.openReplay.empty());
        ui.detail->Show();
        Put(ui.dName, Plain(Short(isScore ? row.score->name : row.player->name, 24)));
        if (!isScore) {
            auto const& p = *row.player;
            Put(ui.dSub, "#" + std::to_string(p.rank) + (cat.empty() ? "" : " in this category"));
            Put(ui.dLines, "Level " + std::to_string(p.lvl) + "\n" + Number(p.passes) + " passes\n" + Number(p.points) + " points");
            return;
        }
        auto const& s = *row.score;
        std::string when;
        if (s.at > 0) {
            char text[32];
            time_t at = (time_t) s.at;
            tm local{};
            localtime_r(&at, &local);
            strftime(text, sizeof text, ", %d %b %Y", &local);
            when = text;
        }
        Put(ui.dSub, (s.status == "pass" && s.rank > 0 ? "#" + std::to_string(s.rank) + " on this map" : s.status == "pending" ? "Waiting for review" : "Not a pass") + when);
        std::string lines = s.acc ? "<b>" + Fixed(*s.acc, 2) + "%</b>, " + Number(s.score) + " points" : Number(s.score) + " points";
        if (data && data->mine && data->mine->id != s.id && data->mine->acc && s.acc) {
            float gap = *s.acc - *data->mine->acc;
            lines += " (" + Fixed(std::abs(gap), 2) + (gap >= 0 ? "% ahead of you)" : "% behind you)");
        }
        lines += s.fc ? "\nFull combo" : "\n" + std::to_string(s.miss) + " misses and bad cuts";
        if (s.cut >= 0)
            lines += "\n" + std::to_string(s.cut) + " of 115 points per hit" + (s.cheese ? "  <color=#ffb454>flagged as cheesed</color>" : "");
        if (!s.mods.empty())
            lines += "\nModifiers: " + Plain(s.mods);
        Put(ui.dLines, lines);
    }

    void OpenAccount() {
        ui.account->Show();
        auto const& p = Session::Player();
        Put(ui.aWho, p ? "You are " + Plain(p->name) : "Not linked yet");
        Put(ui.aSay, "Paste a BeatLeader, ScoreSaber or Challenge Board profile link, or type your BeatLeader or Steam number.");
    }

    void LinkPressed(bool automatic) {
        auto told = [](bool ok, std::string text) {
            if (!Alive())
                return;
            Put(ui.aSay, (ok ? "<color=#7cff7c>" : "<color=#ff9a9a>") + text + "</color>");
            auto const& p = Session::Player();
            Put(ui.aWho, ok ? text : p ? "You are " + Plain(p->name) : "Not linked yet");
        };
        Put(ui.aSay, "Looking you up");
        if (automatic)
            Session::FindAgain(told);
        else
            Session::Link(ui.aInput ? static_cast<std::string>(ui.aInput->get_text()) : "", told);
    }

    // ---------- building ----------

    Transform* Popup(Transform* root, BSML::ModalView*& modal, float w, float h) {
        modal = BSML::Lite::CreateModal(root, {0, 0}, {w, h}, nullptr, true);
        return Box(modal->get_transform(), "Content", 0, 0, w, h);
    }

    void Build(ChallengeBoard::BoardView* self) {
        ui = Widgets{};
        Pictures::Forget();
        auto root = Box(self->get_transform(), "ChallengeBoard", 0, 0, W, 75);
        root->set_anchorMin({0.5f, 0.5f});
        root->set_anchorMax({0.5f, 0.5f});
        root->set_pivot({0.5f, 0.5f});
        // a little smaller and to the left, which leaves room for the arrow inside the area that can be pressed
        root->set_localScale({0.87f, 0.87f, 1});
        root->set_anchoredPosition({-4.8f, 1});

        auto bar = Box(root, "Bar", 0, 0, W, 9.4f);
        ui.bar = Background(bar);
        ui.strip = Image(Box(bar, "Strip", 1, 1.4f, 0.7f, 6.6f));
        ui.strip->set_preserveAspect(false);
        ui.face = Image(Box(bar, "Face", 3, 1.2f, 7, 7));
        ui.badge = Image(Box(bar, "Badge", 11, 1.2f, 7, 7));
        ui.you = Text(Box(bar, "You", 19.5f, 0.8f, 36, 4.4f), 3.9f);
        ui.youSub = Text(Box(bar, "YouSub", 19.5f, 5, 36, 3.4f), 2.7f);
        ui.youSub->set_color(Soft);
        ui.map = Text(Box(bar, "Map", 56, 0.8f, 22, 4.4f), 3.3f, Align::Right);
        ui.mapSub = Text(Box(bar, "MapSub", 56, 5, 22, 3.4f), 2.6f, Align::Right);
        ui.mapSub->set_color(Soft);
        ui.mapBadge = Image(Box(bar, "MapBadge", 79.5f, 1.2f, 7, 7));

        char const* names[] = {"Leaderboard", "Players", "What to pass", "Playlists"};
        float widths[] = {15, 10, 16, 12}, x = 0.5f;
        for (int i = 0; i < 4; i++) {
            ui.tabs[i] = Link(Box(root, names[i], x, 10, widths[i], 4.6f), names[i], 3.1f, [i]() { Switch((Tab) i); });
            x += widths[i];
        }
        ui.prev = Link(Box(root, "Prev", 58, 10, 4.5f, 4.6f), "&lt;", 3.8f, []() { Turn(-1); }, Align::Center, "Previous page");
        Put(ui.prev, "<\u200B");
        for (int i = 0; i < PageNumbers; i++)
            ui.pages[i].text = Link(Box(root, "Page", 62.5f + i * 4.2f, 10, 4.2f, 4.6f), "", 3.1f, [i]() { GoPage(ui.pages[i].page); }, Align::Center);
        ui.more = Link(Box(root, "Next", 83.5f, 10, 4.5f, 4.6f), ">", 3.8f, []() { Turn(1); }, Align::Center, "Next page");

        ui.guildLogo = Image(Box(root, "GuildLogo", 0.5f, 15, 3.8f, 3.8f));
        ui.guild = Link(Box(root, "Guild", 5, 14.8f, 12, 4.2f), "", 3.1f, OpenGuilds, Align::Left, "Choose a guild");
        ui.status = Text(Box(root, "Status", 17.5f, 14.8f, 42, 4.2f), 2.7f);
        ui.side = Link(Box(root, "Side", 60, 14.8f, 14, 4.2f), "Find me", 2.9f, Side, Align::Right);
        ui.refresh = Link(Box(root, "Refresh", 75, 14.8f, 12.5f, 4.2f), "Refresh", 2.9f, RefreshPressed, Align::Right);
        ui.filters = Box(root, "Filters", 0.5f, 19.2f, W - 1, 4);
        for (int i = 0; i < CatSlots; i++)
            ui.cats[i].text = Link(Box(ui.filters, "Cat", i * 12.4f, 0, 11.8f, 4), "", 2.9f, [i]() { PickCat(ui.cats[i].id); });

        ui.board = Box(root, "Board", 0, 19.4f, W, 50);
        for (int i = 0; i <= RowsPerPage; i++) {
            auto& row = ui.rows[i];
            row.root = Box(ui.board, "Row", 0, i * 4.5f, W, 4.3f);
            row.back = Background(row.root);
            row.rank = Text(Box(row.root, "Rank", 0.5f, 0, 7.5f, 4.3f), 3, Align::Right);
            row.face = Image(Box(row.root, "Face", 9.2f, 0.25f, 3.8f, 3.8f));
            row.badge = Image(Box(row.root, "Badge", 14, 0.1f, 4.1f, 4.1f));
            row.name = Link(Box(row.root, "Name", 19.2f, 0, 37, 4.3f), "", 3.2f, [i]() { Open(ui.rows[i]); });
            row.extra = Text(Box(row.root, "Extra", 56.5f, 0, 16.5f, 4.3f), 2.6f, Align::Right);
            row.acc = Text(Box(row.root, "Acc", 74, 0, 12.5f, 4.3f), 3.2f, Align::Right);
        }

        ui.next = Box(root, "Picks", 0, 23.6f, W, 46);
        for (int i = 0; i < PicksPerPage; i++) {
            auto& row = ui.picks[i];
            row.root = Box(ui.next, "Pick", 0, i * 14.6f, W, 14);
            Paint(Background(row.root), Color(0.04f, 0.04f, 0.06f, 1), 0.65f);
            row.cover = Image(Box(row.root, "Cover", 1.5f, 1.8f, 10.4f, 10.4f));
            row.badge = Image(Box(row.root, "Badge", 13.2f, 3, 8, 8));
            row.name = Text(Box(row.root, "Name", 22.8f, 1, 45, 4), 3.4f);
            row.about = Text(Box(row.root, "About", 22.8f, 5, 45, 3.2f), 2.5f);
            row.about->set_color(Muted);
            row.why = Text(Box(row.root, "Why", 22.8f, 8.2f, 45, 5.2f), 2.3f, Align::TopLeft, true);
            row.why->set_color(Soft);
            row.chance = Text(Box(row.root, "Chance", 69.5f, 1, 8, 4), 2.8f, Align::Center);
            row.chance->set_color(Muted);
            row.skip = Link(Box(row.root, "Skip", 78, 1, 8.5f, 4), "Skip", 2.8f, [i]() { if (auto pick = ui.picks[i].pick) Skip(*pick); }, Align::Center, "Hide this map and find another");
            Tint(row.skip, Muted);
            row.get = Button(Box(row.root, "Get", 69.5f, 5.8f, 17, 6.8f), "Get map", 3, [i]() { if (auto pick = ui.picks[i].pick) PressPick(*pick); });
        }

        ui.lists = Box(root, "Lists", 0, 23.6f, W, 46);
        for (int i = 0; i < ListsPerPage; i++) {
            auto& row = ui.listRows[i];
            row.root = Box(ui.lists, "List", 0, i * 7.4f, W, 7);
            row.back = Background(row.root);
            row.badge = Image(Box(row.root, "Badge", 1.5f, 0.5f, 6, 6));
            row.name = Text(Box(row.root, "Name", 9, 0, 25, 7), 3.5f);
            row.count = Text(Box(row.root, "Count", 34.5f, 0, 13, 7), 2.9f);
            row.all = Button(Box(row.root, "All", 48.5f, 0.6f, 17, 5.8f), "Get all", 2.8f, [i]() { if (auto level = ui.listRows[i].level) SavePlaylist(*level, false); }, "Playlist with every map of this level");
            row.unpassed = Button(Box(row.root, "Unpassed", 66.5f, 0.6f, 20, 5.8f), "Get unpassed", 2.8f, [i]() { if (auto level = ui.listRows[i].level) SavePlaylist(*level, true); }, "Playlist with only the maps you have not passed");
        }

        Arrow(self->get_transform(), "Arrow", ArrowX, []() { Board::Screen::Show(false); });
        Button(Box(root, "Account", 33, 69.6f, 22, 5.6f), "Account", 2.9f, OpenAccount);

        auto d = Popup(root, ui.detail, 72, 45);
        ui.dFace = Image(Box(d, "Face", 3, 3, 11, 11));
        ui.dBadge = Image(Box(d, "Badge", 15.5f, 3, 11, 11));
        ui.dName = Text(Box(d, "Name", 28.5f, 3.4f, 41, 5.6f), 4.6f);
        ui.dSub = Text(Box(d, "Sub", 28.5f, 9.2f, 41, 4), 3);
        ui.dLines = Text(Box(d, "Lines", 3, 16.5f, 66, 18), 3.2f, Align::TopLeft, true);
        ui.dReplay = Button(Box(d, "Replay", 4, 36, 20, 7), "Replay", 3.2f, []() { Browse("https://replay.beatleader.com/?scoreId=" + ui.openReplay); }, "Opens the replay in your browser");
        Button(Box(d, "Profile", 26, 36, 20, 7), "Profile", 3.2f, []() { Browse(std::string(Api::Site) + "/#/player/" + std::to_string(ui.openId) + "?g=" + std::to_string(config.guild)); }, "Opens the profile in your browser");
        Button(Box(d, "Close", 48, 36, 20, 7), "Close", 3.2f, []() { ui.detail->Hide(); });

        auto g = Popup(root, ui.guildMenu, 60, 48);
        Put(Text(Box(g, "Title", 0, 2, 60, 5), 4, Align::Center), "Choose a guild");
        for (int i = 0; i < GuildRows; i++) { // two columns
            auto& slot = ui.guilds[i];
            slot.root = Box(g, "Guild", 3 + (i / 5) * 28, 9 + (i % 5) * 7.4f, 27, 7);
            slot.logo = Image(Box(slot.root, "Logo", 0, 0.5f, 6, 6));
            slot.text = Link(Box(slot.root, "Name", 7.5f, 0, 19.5f, 7), "", 3.4f, [i]() { PickGuild(ui.guilds[i].id); });
        }

        auto a = Popup(root, ui.account, 92, 46);
        Put(Text(Box(a, "Title", 0, 2, 92, 5), 4.2f, Align::Center), "Your account");
        ui.aWho = Text(Box(a, "Who", 3, 7.5f, 86, 4.5f), 3.5f, Align::Center);
        ui.aSay = Text(Box(a, "Say", 5, 12.5f, 82, 8), 2.9f, Align::Center, true);
        auto field = Box(a, "Field", 6, 22, 80, 8);
        ui.aInput = BSML::Lite::CreateStringSetting(field, "Profile", "", {0, 0}, {0, -30, 0});
        if (ui.aInput) {
            auto rect = ui.aInput->GetComponent<RectTransform*>();
            rect->set_anchorMin({0, 0});
            rect->set_anchorMax({1, 1});
            rect->set_offsetMin({0, 0});
            rect->set_offsetMax({0, 0});
        }
        Button(Box(a, "Link", 8, 35, 22, 7), "Link", 3.2f, []() { LinkPressed(false); });
        Button(Box(a, "Auto", 32, 35, 30, 7), "Find automatically", 3.2f, []() { LinkPressed(true); });
        Button(Box(a, "Close", 64, 35, 20, 7), "Close", 3.2f, []() { ui.account->Hide(); });

        ui.built = true;
    }

    void SessionChanged() {
        // the first map can open before we know who is playing, so load again to add your own score
        if (Session::Id() != playerSeen && Shown())
            Load();
        else
            Render();
    }
}

void ChallengeBoard::BoardView::DidActivate(bool firstActivation, bool addedToHierarchy, bool screenSystemEnabling) {
    Guard("Showing the board", [&]() {
        if (firstActivation) {
            logger.info("Building the board");
            Build(this);
            logger.info("Built the board");
            Session::SetListener(SessionChanged);
        }
        if (ui.built)
            Load();
    });
}

void ChallengeBoard::BoardView::DidDeactivate(bool removedFromHierarchy, bool screenSystemDisabling) {
    Guard("Leaving the board", [&]() {
        for (auto modal : {ui.detail, ui.guildMenu, ui.account})
            if (modal && modal->get_gameObject()->get_activeSelf())
                modal->Hide();
    });
}

namespace Board::View {
    HMUI::ViewController* Get() {
        if (!view) {
            ui = Widgets{};
            Pictures::Forget();
            view = BSML::Helpers::CreateViewController<ChallengeBoard::BoardView*>();
        }
        return view.ptr();
    }

    bool Is(HMUI::ViewController* controller) { return controller && view && controller == view.ptr(); }

    void SetMap(GlobalNamespace::BeatmapKey const& selected) {
        std::optional<Key> next;
        std::string id = selected.levelId ? static_cast<std::string>(selected.levelId) : "";
        constexpr std::string_view prefix = "custom_level_";
        int diff = (int) selected.difficulty.value__;
        auto mode = const_cast<GlobalNamespace::BeatmapCharacteristicSO*>(selected.beatmapCharacteristic.unsafePtr());
        if (id.starts_with(prefix) && id.size() >= prefix.size() + 40 && mode && diff >= 0 && diff < 5)
            next = Key{id.substr(prefix.size(), 40), static_cast<std::string>(mode->get_serializedName()), Diffs[diff]};
        if (next == key && data)
            return;
        key = next;
        page = 1;
        data.reset();
        if (Shown())
            Load();
    }

    void Reload() {
        Session::Refresh(true);
        data.reset();
        if (Shown())
            Load();
    }
}

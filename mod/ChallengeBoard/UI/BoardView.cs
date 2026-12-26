using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using BeatSaberMarkupLanguage.Attributes;
using BeatSaberMarkupLanguage.Components;
using BeatSaberMarkupLanguage.Parser;
using BeatSaberMarkupLanguage.ViewControllers;
using HMUI;
using TMPro;
using UnityEngine;
using UnityEngine.UI;
using Zenject;

namespace ChallengeBoard.UI
{
    internal class BoardView : BSMLResourceViewController
    {
        private enum Tab { Board, Players, Next, Playlists }

        private const int RowsPerPage = 10, PlayersPerPage = 9, PicksPerPage = 3, ListsPerPage = 6, PageNumbers = 5, CatSlots = 7, GuildRows = 9, MaxSkipped = 300; // the last row is kept for your own score
        private const string CustomPrefix = "custom_level_", MoreCats = "more";

        public override string ResourceName => "ChallengeBoard.UI.BoardView.bsml";

        [Inject] private readonly BoardApi _api = null!;
        [Inject] private readonly Session _session = null!;
        [Inject] private readonly Settings _settings = null!;
        [Inject] private readonly MapInstaller _maps = null!;
        [Inject] private readonly Playlists _playlists = null!;
        [Inject] private readonly MapJumper _jumper = null!;
        [Inject] private readonly Pictures _pictures = null!;

        [UIValue("rows")] private List<object> Rows => _rows ??= Enumerable.Range(0, RowsPerPage + 1).Select(_ => (object)new ScoreRowView(_pictures, Open)).ToList();
        [UIValue("picks")] private List<object> Picks => _picks ??= Enumerable.Range(0, PicksPerPage).Select(_ => (object)new PickRowView(_pictures, PressPick, SkipPick)).ToList();
        [UIValue("cats")] private List<object> Cats => _cats ??= Enumerable.Range(0, CatSlots).Select(_ => (object)new CatView(PickCat)).ToList();
        [UIValue("lists")] private List<object> Lists => _lists ??= Enumerable.Range(0, ListsPerPage).Select(_ => (object)new PlaylistRowView(_pictures, GetPlaylist)).ToList();
        [UIValue("pages")] private List<object> Pages => _pages ??= Enumerable.Range(0, PageNumbers).Select(_ => (object)new PageView(GoPage)).ToList();
        [UIValue("guilds-left")] private List<object> GuildsLeft => _left ??= Enumerable.Range(0, GuildRows).Select(_ => (object)new GuildView(_pictures, PickGuild)).ToList();
        [UIValue("guilds-right")] private List<object> GuildsRight => _right ??= Enumerable.Range(0, GuildRows).Select(_ => (object)new GuildView(_pictures, PickGuild)).ToList();
        private List<object>? _rows, _picks, _cats, _pages, _lists, _left, _right;

        [UIParams] private readonly BSMLParserParams _events = null!;
        [UIObject("board")] private readonly GameObject _boardRoot = null!;
        [UIObject("next")] private readonly GameObject _nextRoot = null!;
        [UIObject("playlists")] private readonly GameObject _playlistsRoot = null!;
        [UIObject("filters")] private readonly GameObject _filters = null!;
        [UIComponent("status")] private readonly TextMeshProUGUI _status = null!;
        [UIComponent("tab-board")] private readonly ClickableText _tabBoard = null!;
        [UIComponent("tab-players")] private readonly ClickableText _tabPlayers = null!;
        [UIComponent("tab-next")] private readonly ClickableText _tabNext = null!;
        [UIComponent("tab-playlists")] private readonly ClickableText _tabPlaylists = null!;
        [UIComponent("guild")] private readonly ClickableText _guild = null!;
        [UIComponent("guild-logo")] private readonly Image _guildLogo = null!;
        [UIComponent("prev")] private readonly ClickableText _prev = null!;
        [UIComponent("more")] private readonly ClickableText _more = null!;
        [UIComponent("find-me")] private readonly ClickableText _findMe = null!;
        [UIComponent("refresh")] private readonly ClickableText _refresh = null!;

        [UIComponent("detail")] private readonly ModalView _detail = null!;
        [UIComponent("guild-menu")] private readonly ModalView _guildMenu = null!;
        [UIComponent("d-face")] private readonly Image _dFace = null!;
        [UIComponent("d-badge")] private readonly Image _dBadge = null!;
        [UIComponent("d-name")] private readonly TextMeshProUGUI _dName = null!;
        [UIComponent("d-sub")] private readonly TextMeshProUGUI _dSub = null!;
        [UIComponent("d-lines")] private readonly TextMeshProUGUI _dLines = null!;
        [UIComponent("d-replay")] private readonly Button _dReplay = null!;
        private PictureSlot _dFaceSlot = null!, _dBadgeSlot = null!;
        private PictureSlot? _guildLogoSlot;
        private Transform _detailHome = null!, _guildMenuHome = null!;
        private int _openId;
        private string? _openReplay;

        private readonly HashSet<int> _getting = new();
        private CancellationTokenSource? _load;
        private (string hash, string mode, string diff)? _key;
        private MapBoard? _data;
        private PlayerPage? _players;
        private LevelList? _levels;
        private PickList? _list;
        private string? _progress; // while every playlist is being saved
        private string? _note, _say; // _note takes the place of the list, _say is shown above it
        private string _cat = "";
        private bool _ready, _jumping, _dry, _savingList;
        private (int, int?) _listFor;
        private Tab _tab;
        private int _page = 1, _playerPage = 1, _pickPage, _playerSeen, _listPage, _catPage;

        public event Action<MapBoard?>? MapLoaded;

        [UIAction("#post-parse")]
        private void Parsed()
        {
            _dFaceSlot = new PictureSlot(_dFace);
            _dBadgeSlot = new PictureSlot(_dBadge);
            _detailHome = _detail.transform.parent;
            _guildMenuHome = _guildMenu.transform.parent;
            _ready = true;
            _session.Changed += SessionChanged;
            SessionChanged();
        }

        protected override void DidDeactivate(bool removedFromHierarchy, bool screenSystemDisabling)
        {
            if (_ready)
            {
                CloseNow(_detail, _detailHome);
                CloseNow(_guildMenu, _guildMenuHome);
            }
            base.DidDeactivate(removedFromHierarchy, screenSystemDisabling);
        }

        private static void CloseNow(ModalView popup, Transform home)
        {
            if (!popup.gameObject.activeSelf) return;
            popup.Hide(false);
            popup.transform.SetParent(home, true);
        }

        protected override void OnDestroy()
        {
            if (_ready) _session.Changed -= SessionChanged;
            _ready = false;
            _load?.Cancel();
            base.OnDestroy();
        }

        private void SessionChanged()
        {
            // the first map can open before we know who is playing, so load again to add your own score
            if (_session.Id != _playerSeen) _ = Load();
            else Render();
        }

        public void SetMap(BeatmapKey key)
        {
            _page = 1;
            _data = null;
            var id = key.levelId ?? "";
            _key = id.StartsWith(CustomPrefix, StringComparison.Ordinal) && id.Length >= CustomPrefix.Length + 40
                ? (id.Substring(CustomPrefix.Length, 40), key.beatmapCharacteristic.serializedName, key.difficulty.ToString())
                : null;
            MapLoaded?.Invoke(null);
            _ = Load();
        }

        private async Task Load(bool seekMe = false, bool more = false)
        {
            _load?.Cancel();
            var source = _load = new CancellationTokenSource();
            var ct = source.Token;
            _playerSeen = _session.Id;
            _note = more ? "Finding more maps" : "Loading";
            _say = null;
            Render();
            try
            {
                if (_levels == null || _levels.Guild != _settings.Guild)
                {
                    var levels = await _api.Levels(ct);
                    if (ct.IsCancellationRequested) return;
                    _levels = levels;
                    _settings.Guild = levels.Guild; // the board falls back to the first guild when one is gone
                    _session.Guild = levels.Guilds.FirstOrDefault(g => g.Id == levels.Guild);
                }
                // the bar above always describes the chosen map, whichever tab is open
                if (_key != null && (_tab == Tab.Board || _data == null))
                {
                    var (hash, mode, diff) = _key.Value;
                    var data = await _api.Map(hash, mode, diff, _page, _session.Id, ct);
                    if (ct.IsCancellationRequested) return;
                    // scores waiting for review are listed without a rank, which can push yours one page on
                    if (seekMe && data.Board != null && data.Mine != null && data.Board.Rows.All(r => r.Id != data.Mine.Id) && _page < data.Board.Pages)
                    {
                        _page++;
                        data = await _api.Map(hash, mode, diff, _page, data.Mine.Id, ct);
                        if (ct.IsCancellationRequested) return;
                    }
                    _data = data;
                    MapLoaded?.Invoke(data);
                }
                switch (_tab)
                {
                    case Tab.Board:
                        _note = _key == null ? "Pick a custom map to see its board"
                            : !_data!.Ranked ? NotRanked(_data)
                            : _data.Board!.Rows.Count == 0 ? "No passes yet. Be the first!" : null;
                        break;
                    case Tab.Players:
                        var players = await _api.Players(_cat, _playerPage, PlayersPerPage, ct);
                        if (ct.IsCancellationRequested) return;
                        _players = players;
                        _note = players.Players.Count == 0 ? "No players here yet" : null;
                        break;
                    case Tab.Playlists:
                        await _session.Refresh();
                        if (ct.IsCancellationRequested) return;
                        _note = LevelsShown().Count == 0 ? "No playlists here" : null;
                        break;
                    default:
                        await _session.Refresh();
                        if (ct.IsCancellationRequested) return;
                        if (_session.Player == null) { _note = _session.Problem ?? "Finding your account"; break; }
                        var now = (_session.Player.Passes, _session.Player.Lvl);
                        if (_list == null || _listFor != now) // a new pass changes what is worth playing
                        {
                            var list = await _api.Picks(_session.Player.Id, _cat, Array.Empty<int>(), ct);
                            if (ct.IsCancellationRequested) return;
                            _list = list;
                            _listFor = now;
                            _dry = false;
                        }
                        var had = Visible().Count;
                        if (more || (had < PicksPerPage && !_dry))
                        {
                            var known = new HashSet<int>(_list.Picks.Select(p => p.Id));
                            var extra = await _api.Picks(_session.Player.Id, _cat, Skipped().Concat(known).Distinct().ToList(), ct);
                            if (ct.IsCancellationRequested) return;
                            var fresh = extra.Picks.Where(p => known.Add(p.Id)).ToList();
                            _list.Picks.AddRange(fresh);
                            _dry = fresh.Count == 0;
                            if (more && !_dry) { _pickPage = had / PicksPerPage; _say = $"{fresh.Count} more maps"; }
                            else if (more) _say = "That is every map near your level for now";
                        }
                        _note = Visible().Count == 0 ? "No picks here right now" : null;
                        break;
                }
            }
            catch (Exception) when (ct.IsCancellationRequested) { return; }
            catch (Exception e)
            {
                _note = e is BoardException ? e.Message : "Could not reach The Challenge Board";
                Plugin.Log.Warn($"Board request failed: {e.Message}");
            }
            if (!ct.IsCancellationRequested) Render();
        }

        private string GuildName => _session.Guild?.Small ?? "this guild";

        private string NotRanked(MapBoard data)
        {
            var other = data.Others.FirstOrDefault();
            return other == null ? $"This map is not ranked in {GuildName}" : $"Not in {GuildName}, but it is Lvl {other.Lvl} in {other.Small}";
        }

        private List<LevelInfo> LevelsShown()
        {
            if (_levels == null) return new List<LevelInfo>();
            var list = _cat == "" ? _levels.Levels : _levels.CatLevels.TryGetValue(_cat, out var own) ? own : new List<LevelInfo>();
            return list.Where(l => l.Total > 0).ToList();
        }

        private void Render()
        {
            if (!_ready) return;
            var accent = Theme.Text(_session.Accent);
            _boardRoot.SetActive(_tab == Tab.Board || _tab == Tab.Players);
            _playlistsRoot.SetActive(_tab == Tab.Playlists);
            _nextRoot.SetActive(_tab == Tab.Next);
            _filters.SetActive(_tab != Tab.Board);
            Mark(_tabBoard, _tab == Tab.Board, accent);
            Mark(_tabPlayers, _tab == Tab.Players, accent);
            Mark(_tabNext, _tab == Tab.Next, accent);
            Mark(_tabPlaylists, _tab == Tab.Playlists, accent);
            var cats = new List<Category> { new() { Name = "All" } };
            if (_session.Guild != null) cats.AddRange(_session.Guild.Cats);
            if (cats.Count > CatSlots) // some guilds have more categories than fit, so the last slot turns to the rest
            {
                var each = CatSlots - 2; // All and More stay in place
                var rest = cats.Skip(1).ToList();
                var turns = (rest.Count + each - 1) / each;
                _catPage %= turns;
                cats = cats.Take(1).Concat(rest.Skip(_catPage * each).Take(each)).Append(new Category { Id = MoreCats, Name = "More >" }).ToList();
            }
            for (var i = 0; i < CatSlots; i++) ((CatView)Cats[i]).Show(i < cats.Count ? cats[i] : null, i < cats.Count && cats[i].Id == _cat, accent);
            Theme.Put(_guild, $"<b>{Theme.Plain(_session.Guild?.Small ?? "")}</b>{(_levels?.Guilds.Count > 1 ? " >" : "")}");
            _guild.DefaultColor = accent;
            (_guildLogoSlot ??= new PictureSlot(_guildLogo)).Show(_session.Guild == null ? null : _pictures.Logo(_session.Guild.Id));
            _refresh.DefaultColor = _tab == Tab.Next ? accent : Theme.Muted;
            Theme.Put(_refresh, _tab == Tab.Next ? "More maps" : "Refresh");
            Theme.Put(_findMe, _tab == Tab.Next ? "Undo skip" : _tab == Tab.Playlists ? $"<b>Get all {LevelsShown().Count}</b>" : "Find me");
            _findMe.DefaultColor = _tab != Tab.Playlists ? Theme.Muted : _savingList ? new Color(1f, 1f, 1f, 0.3f) : accent;

            var (page, pages) = _tab switch { Tab.Board => ShowBoard(), Tab.Players => ShowPlayers(), Tab.Playlists => ShowPlaylists(), _ => ShowPicks() };
            _status.color = _note == null ? new Color(0.8f, 0.83f, 0.9f) : Color.white;
            var from = Math.Max(1, Math.Min(page - PageNumbers / 2, pages - PageNumbers + 1));
            for (var i = 0; i < PageNumbers; i++) ((PageView)Pages[i]).Show(from + i <= pages && pages > 1 ? from + i : 0, from + i == page && pages > 1, accent);
            _prev.DefaultColor = page > 1 ? Color.white : new Color(1f, 1f, 1f, 0.2f);
            _more.DefaultColor = page < pages ? Color.white : new Color(1f, 1f, 1f, 0.2f);
            _findMe.gameObject.SetActive(_tab == Tab.Board ? _data?.Mine != null && _data.Mine.Rank > 0 : _tab == Tab.Players ? _cat == "" && _session.Player is { Est: false, Lvl: not null } : _tab == Tab.Next ? _settings.Skipped.Length > 0 : _note == null && LevelsShown().Count > 1);
        }

        private (int, int) ShowBoard()
        {
            var board = _data?.Board;
            var scores = board?.Rows ?? new List<ScoreRow>();
            var mine = _data?.Mine;
            for (var i = 0; i < RowsPerPage; i++)
            {
                var row = (ScoreRowView)Rows[i];
                if (i < scores.Count) row.Show(scores[i], scores[i].Id == _session.Player?.Id, _session.Accent); else row.Hide();
            }
            var last = (ScoreRowView)Rows[RowsPerPage];
            if (mine != null && scores.All(s => s.Id != mine.Id)) last.Show(mine, true, _session.Accent); else last.Hide();
            var you = _session.Player == null ? "" : _session.Player.Est ? $", you are not in {GuildName} yet" : mine == null ? ", you have not passed it" : mine.Status == "pass" && mine.Rank > 0 ? $", you are #{mine.Rank}" : mine.Status == "pending" ? ", yours is in review" : ", yours did not count as a pass";
            Theme.Put(_status, _note ?? $"{board?.Total ?? 0} players{you}");
            return (board?.Page ?? 1, board?.Pages ?? 1);
        }

        private (int, int) ShowPlayers()
        {
            var list = _players?.Players ?? new List<PlayerRow>();
            var me = _session.Player;
            for (var i = 0; i < RowsPerPage; i++)
            {
                var row = (ScoreRowView)Rows[i];
                if (i < list.Count && i < PlayersPerPage) row.Show(list[i], list[i].Id == me?.Id, _session.Accent); else row.Hide();
            }
            var last = (ScoreRowView)Rows[RowsPerPage];
            if (_note == null && _cat == "" && me is { Est: false, Lvl: not null } && list.All(p => p.Id != me.Id))
                last.Show(new PlayerRow { Id = me.Id, Rank = me.Rank, Name = me.Name, Lvl = me.Lvl, Color = me.Color, Passes = me.Passes, Points = me.Points }, true, _session.Accent);
            else last.Hide();
            Theme.Put(_status, _note ?? $"{_players?.Total ?? 0} players by level");
            return (_players?.Page ?? 1, _players?.Pages ?? 1);
        }

        private (int, int) ShowPicks()
        {
            var all = Visible();
            var pages = Math.Max(1, (all.Count + PicksPerPage - 1) / PicksPerPage);
            _pickPage = Mathf.Clamp(_pickPage, 0, pages - 1);
            for (var i = 0; i < PicksPerPage; i++)
            {
                var row = (PickRowView)Picks[i];
                var at = _pickPage * PicksPerPage + i;
                if (_note == null && at < all.Count) row.Show(all[at], _maps.Has(all[at].Hash), _getting.Contains(all[at].Id)); else row.Hide();
            }
            Theme.Put(_status, _note ?? Theme.Plain(Theme.Short(_say ?? FirstSentence(_list?.Summary ?? ""), 44)));
            return (_pickPage + 1, pages);
        }

        private (int, int) ShowPlaylists()
        {
            var all = LevelsShown();
            var me = _session.Player;
            var level = me?.Lvl ?? 0; // in a category the next level is the first one above your overall level, which is close enough to start from
            var next = all.FindIndex(l => l.Order > level);
            var pages = Math.Max(1, (all.Count + ListsPerPage - 1) / ListsPerPage);
            if (_listPage == 0 && me != null && all.Count > 0) _listPage = Math.Max(0, next) / ListsPerPage + 1; // open where you are
            var page = Mathf.Clamp(_listPage, 1, pages);
            var cat = CatName();
            for (var i = 0; i < ListsPerPage; i++)
            {
                var row = (PlaylistRowView)Lists[i];
                var at = (page - 1) * ListsPerPage + i;
                if (_note != null || at >= all.Count) { row.Hide(); continue; }
                row.Show(all[at], _cat == "" && me != null && at == next, me is { Est: false }, _playlists.Has(GuildName, cat, all[at], false), _playlists.Has(GuildName, cat, all[at], true), _savingList, _session.Accent);
            }
            Theme.Put(_status, _note ?? _progress ?? _say ?? $"{(cat == "" ? "" : cat + ", ")}{all.Count} levels");
            return (page, pages);
        }

        private string CatName() => _session.Guild?.Cats.FirstOrDefault(c => c.Id == _cat)?.Name ?? "";

        private async void GetPlaylist(LevelInfo level, bool unpassed)
        {
            if (_savingList) return;
            _savingList = true;
            _say = $"Getting {level.Name}";
            Render();
            string say;
            try { say = await _playlists.Save(GuildName, CatName(), level, unpassed ? _session.Id : 0); }
            catch (Exception e)
            {
                say = e is BoardException ? e.Message : "That did not work. Try again.";
                Plugin.Log.Warn($"Playlist download failed: {e}");
            }
            _savingList = false;
            _say = say;
            Render();
        }

        private async void GetAllPlaylists()
        {
            var levels = LevelsShown();
            if (_savingList || levels.Count == 0) return;
            var guild = _settings.Guild;
            var cat = _cat;
            _savingList = true;
            string say;
            try
            {
                say = await _playlists.SaveAll(GuildName, CatName(), levels, at =>
                {
                    _progress = $"Getting {at} of {levels.Count}";
                    if (_tab == Tab.Playlists) Render();
                    return _ready && _settings.Guild == guild; // stops if you switch guild
                });
            }
            catch (Exception e)
            {
                say = "That did not work. Try again.";
                Plugin.Log.Warn($"Playlist download failed: {e}");
            }
            _savingList = false;
            _progress = null;
            if (_tab == Tab.Playlists && _settings.Guild == guild && _cat == cat) _say = say;
            Render();
        }

        private static string FirstSentence(string s)
        {
            var end = s.IndexOf(". ", StringComparison.Ordinal);
            return end < 0 ? s : s.Substring(0, end + 1);
        }

        private static void Mark(ClickableText tab, bool on, Color accent)
        {
            tab.DefaultColor = on ? accent : Theme.Muted;
            tab.fontStyle = on ? FontStyles.Bold | FontStyles.Underline : FontStyles.Normal;
        }

        private void Turn(int by) => GoPage(by + (_tab switch { Tab.Next => _pickPage + 1, Tab.Players => _players?.Page ?? 1, Tab.Playlists => Math.Max(1, _listPage), _ => _data?.Board?.Page ?? 1 }));

        private void GoPage(int page)
        {
            switch (_tab)
            {
                case Tab.Next:
                    _pickPage = page - 1; // Render keeps it in range
                    Render();
                    return;
                case Tab.Playlists:
                    _listPage = Mathf.Clamp(page, 1, Math.Max(1, (LevelsShown().Count + ListsPerPage - 1) / ListsPerPage));
                    Render();
                    return;
                case Tab.Players:
                    if (page < 1 || page > (_players?.Pages ?? 1)) return;
                    _playerPage = page;
                    break;
                default:
                    if (page < 1 || page > (_data?.Board?.Pages ?? 1)) return;
                    _page = page;
                    break;
            }
            _ = Load();
        }

        private List<int> Skipped() => _settings.Skipped.Split(',').Select(s => int.TryParse(s, out var id) ? id : 0).Where(id => id > 0).ToList();

        private List<Pick> Visible()
        {
            var skipped = new HashSet<int>(Skipped());
            return _list?.Picks.Where(p => !skipped.Contains(p.Id)).ToList() ?? new List<Pick>();
        }

        private void SkipPick(Pick pick)
        {
            var ids = Skipped();
            ids.Remove(pick.Id);
            ids.Add(pick.Id);
            _settings.Skipped = string.Join(",", ids.Skip(Math.Max(0, ids.Count - MaxSkipped)));
            _say = $"Skipped {Theme.Short(pick.Name, 28)}";
            if (Visible().Count < PicksPerPage && !_dry) _ = Load(); else Render();
        }

        private void UndoSkip()
        {
            var ids = Skipped();
            if (ids.Count == 0) return;
            var id = ids[ids.Count - 1];
            ids.RemoveAt(ids.Count - 1);
            _settings.Skipped = string.Join(",", ids);
            var back = _list?.Picks.FindIndex(p => p.Id == id) ?? -1;
            _say = back < 0 ? "Your last skipped map can be picked again" : $"Brought back {Theme.Short(_list!.Picks[back].Name, 28)}";
            if (back >= 0) { _note = null; _pickPage = Math.Max(0, Visible().FindIndex(p => p.Id == id)) / PicksPerPage; }
            Render();
        }

        private void Switch(Tab tab)
        {
            if (_tab == tab) return;
            _tab = tab;
            _ = Load();
        }

        private void PickCat(string cat)
        {
            if (cat == MoreCats) { _catPage++; Render(); return; }
            if (_cat == cat) return;
            _cat = cat;
            _playerPage = 1;
            _pickPage = 0;
            _listPage = 0;
            _list = null;
            _ = Load();
        }

        [UIAction("show-board")] private void OnBoard() => Switch(Tab.Board);
        [UIAction("show-players")] private void OnPlayers() => Switch(Tab.Players);
        [UIAction("show-next")] private void OnNext() => Switch(Tab.Next);
        [UIAction("show-playlists")] private void OnPlaylists() => Switch(Tab.Playlists);

        [UIAction("pick-guild")]
        private void OpenGuilds()
        {
            if (_levels == null || _levels.Guilds.Count < 2) return;
            var all = _levels.Guilds;
            var half = Math.Min(GuildRows, (all.Count + 1) / 2);
            _events.EmitEvent("show-guilds");
            for (var i = 0; i < GuildRows; i++)
            {
                var left = i < half ? all[i] : null;
                var right = half + i < all.Count ? all[half + i] : null;
                ((GuildView)GuildsLeft[i]).Show(left, left?.Id == _settings.Guild, Theme.Text(_session.Accent));
                ((GuildView)GuildsRight[i]).Show(right, right?.Id == _settings.Guild, Theme.Text(_session.Accent));
            }
        }

        private void PickGuild(GuildInfo guild)
        {
            _events.EmitEvent("hide-guilds");
            if (guild.Id == _settings.Guild) return;
            _settings.Guild = guild.Id;
            _cat = "";
            _data = null;
            _players = null;
            _list = null;
            _page = _playerPage = 1;
            _pickPage = _listPage = _catPage = 0;
            MapLoaded?.Invoke(null);
            _session.SwitchGuild(guild);
            _ = Load();
        }

        [UIAction("prev")] private void Prev() => Turn(-1);
        [UIAction("more")] private void More() => Turn(1);

        [UIAction("find-me")]
        private void FindMe()
        {
            if (_tab == Tab.Next) { UndoSkip(); return; }
            if (_tab == Tab.Playlists) { GetAllPlaylists(); return; }
            if (_tab == Tab.Players) _playerPage = Math.Max(1, ((_session.Player?.Rank ?? 1) + PlayersPerPage - 1) / PlayersPerPage);
            else _page = Math.Max(1, ((_data?.Mine?.Rank ?? 1) + RowsPerPage - 1) / RowsPerPage);
            _ = Load(true);
        }

        [UIAction("refresh")]
        private void Refresh()
        {
            if (_tab == Tab.Next)
            {
                // after an error there may be no list yet, so this also works as try again
                if (_note is not ("Finding more maps" or "Loading")) _ = Load(more: _list != null && _note == null || _dry);
                return;
            }
            _ = _session.Refresh(true);
            _ = Load();
        }

        private void Open(ScoreRow? s, PlayerRow? p)
        {
            if (s == null && p == null) return;
            _openId = s?.Id ?? p!.Id;
            _openReplay = s?.Bl;
            var level = s != null ? s.Lvl : p!.Lvl;
            _dFaceSlot.Show(_pictures.Face(_openId));
            _dBadgeSlot.Show(level is > 0 ? _pictures.Badge(level.Value) : null);
            Theme.Put(_dName, Theme.Plain(Theme.Short(s?.Name ?? p!.Name, 24)));
            _dReplay.gameObject.SetActive(_openReplay != null);
            if (s != null)
            {
                _dSub.text = (s.Status == "pass" && s.Rank > 0 ? $"#{s.Rank} on this map" : s.Status == "pending" ? "Waiting for review" : "Not a pass")
                    + (s.At is > 0 ? ", " + DateTimeOffset.FromUnixTimeSeconds(s.At.Value).LocalDateTime.ToString("d MMM yyyy") : "");
                var lines = new List<string>();
                var mine = _data?.Mine;
                var gap = mine != null && mine.Id != s.Id && mine.Acc != null && s.Acc != null ? s.Acc.Value - mine.Acc.Value : (float?)null;
                lines.Add((s.Acc == null ? $"{s.Score:N0} points" : $"<b>{s.Acc:F2}%</b>, {s.Score:N0} points") + (gap == null ? "" : gap >= 0 ? $" ({gap:F2}% ahead of you)" : $" ({-gap:F2}% behind you)"));
                lines.Add(s.Fc ? "Full combo" : $"{s.Miss} misses and bad cuts");
                if (s.Cut != null) lines.Add($"{s.Cut} of 115 points per hit" + (s.Cheese ? "  <color=#ffb454>flagged as cheesed</color>" : ""));
                if (s.Mods.Length > 0) lines.Add("Modifiers: " + s.Mods);
                Theme.Put(_dLines, string.Join("\n", lines));
            }
            else
            {
                _dSub.text = $"#{p!.Rank}{(_cat == "" ? "" : " in this category")}";
                Theme.Put(_dLines, $"Level {p.Lvl ?? 0}\n{p.Passes:N0} passes\n{p.Points:N0} points");
            }
            _events.EmitEvent("show-detail");
        }

        [UIAction("replay")]
        private void Replay()
        {
            if (_openReplay != null) Browse("https://replay.beatleader.com/?scoreId=" + Uri.EscapeDataString(_openReplay));
        }

        [UIAction("profile")] private void Profile() => Browse($"{_api.Site}/#/player/{_openId}?g={_api.Guild}");

        private void Browse(string url)
        {
            Application.OpenURL(url);
            _events.EmitEvent("hide-detail");
            Theme.Put(_status, "Opened in your browser");
        }

        private void PressPick(Pick pick)
        {
            if (_maps.Has(pick.Hash)) GoTo(pick); else GetMap(pick);
        }

        /// <summary>Opens the map in the song list on the picked difficulty, with its board beside it.</summary>
        private async void GoTo(Pick pick)
        {
            if (_jumping) return;
            _jumping = true;
            try
            {
                await _jumper.Open(pick);
                if (_ready) Switch(Tab.Board);
            }
            catch (Exception e)
            {
                Plugin.Log.Warn($"Could not open the map: {e}");
                if (_ready) Theme.Put(_status, e is BoardException ? e.Message : "Could not open that map. You can find it in Custom Levels.");
            }
            _jumping = false;
        }

        private async void GetMap(Pick pick)
        {
            if (!_getting.Add(pick.Id)) return;
            Render();
            string? problem = null;
            try { await _maps.Install(pick); }
            catch (Exception e)
            {
                problem = e is BoardException ? e.Message : "That download did not work. Try again.";
                Plugin.Log.Warn($"Map download failed: {e}");
            }
            _getting.Remove(pick.Id);
            if (!_ready) return;
            _say = problem ?? $"Downloaded {Theme.Short(pick.Name, 28)}. Press Go to map.";
            Render();
        }
    }
}

using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using BeatSaberMarkupLanguage.Attributes;
using BeatSaberMarkupLanguage.ViewControllers;
using TMPro;
using UnityEngine;
using UnityEngine.UI;
using Zenject;

namespace ChallengeBoard.UI
{
    internal class BoardView : BSMLResourceViewController
    {
        private const int PicksPerPage = 4;
        private const string CustomPrefix = "custom_level_";

        public override string ResourceName => "ChallengeBoard.UI.BoardView.bsml";

        [Inject] private readonly BoardApi _api = null!;
        [Inject] private readonly Session _session = null!;
        [Inject] private readonly MapInstaller _maps = null!;

        [UIValue("rows")] private readonly List<object> _rows = Enumerable.Range(0, 10).Select(_ => (object)new ScoreRowView()).ToList();
        [UIValue("picks")] private List<object> Picks => _picks ??= Enumerable.Range(0, PicksPerPage).Select(_ => (object)new PickRowView(GetMap)).ToList();
        private List<object>? _picks;

        [UIObject("board")] private readonly GameObject _boardRoot = null!;
        [UIObject("next")] private readonly GameObject _nextRoot = null!;
        [UIComponent("status")] private readonly TextMeshProUGUI _status = null!;
        [UIComponent("page")] private readonly TextMeshProUGUI _pageText = null!;
        [UIComponent("tab-board")] private readonly Button _tabBoard = null!;
        [UIComponent("tab-next")] private readonly Button _tabNext = null!;
        [UIComponent("sign-in")] private readonly Button _signIn = null!;
        [UIComponent("prev")] private readonly Button _prev = null!;
        [UIComponent("more")] private readonly Button _more = null!;

        private readonly HashSet<int> _getting = new();
        private CancellationTokenSource? _load, _login;
        private (string hash, string mode, string diff)? _key;
        private MapBoard? _data;
        private PickList? _list;
        private string? _note;
        private bool _ready, _showNext;
        private int _page = 1, _pickPage;

        public event Action<MapBoard?>? MapLoaded;

        [UIAction("#post-parse")]
        private void Parsed()
        {
            _ready = true;
            _session.Changed += Render;
            Render();
        }

        protected override void OnDestroy()
        {
            if (_ready) _session.Changed -= Render;
            _ready = false;
            _load?.Cancel();
            _login?.Cancel();
            base.OnDestroy();
        }

        public void SetMap(BeatmapKey key)
        {
            _page = 1;
            _data = null;
            _list = null; // a new pass may have changed the picks
            var id = key.levelId ?? "";
            _key = id.StartsWith(CustomPrefix, StringComparison.Ordinal) && id.Length >= CustomPrefix.Length + 40
                ? (id.Substring(CustomPrefix.Length, 40), key.beatmapCharacteristic.serializedName, key.difficulty.ToString())
                : null;
            MapLoaded?.Invoke(null);
            _ = Load();
        }

        private async Task Load()
        {
            _load?.Cancel();
            var source = _load = new CancellationTokenSource();
            var ct = source.Token;
            _note = "Loading";
            Render();
            try
            {
                if (_showNext)
                {
                    await _session.Refresh();
                    if (ct.IsCancellationRequested) return;
                    if (_session.Player == null) _note = _session.Problem ?? "Sign in to get your picks";
                    else
                    {
                        _list ??= await _api.Picks(_session.Player.Id, ct);
                        _note = null;
                    }
                }
                else if (_key == null) _note = "Pick a custom map to see its board";
                else
                {
                    var (hash, mode, diff) = _key.Value;
                    var data = await _api.Map(hash, mode, diff, _page, ct);
                    if (ct.IsCancellationRequested) return;
                    _data = data;
                    _note = !data.Ranked ? "This map is not ranked on Challenge Saber" : data.Board!.Rows.Count == 0 ? "No passes yet. Be the first!" : null;
                    MapLoaded?.Invoke(data);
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

        private void Render()
        {
            if (!_ready) return;
            var accent = Theme.Text(_session.Accent);
            _boardRoot.SetActive(!_showNext);
            _nextRoot.SetActive(_showNext);
            Tab(_tabBoard, !_showNext, accent);
            Tab(_tabNext, _showNext, accent);
            _signIn.gameObject.SetActive(!_session.SignedIn);

            int page = 1, pages = 1;
            if (_showNext)
            {
                var all = _list?.Picks ?? new List<Pick>();
                pages = Math.Max(1, (all.Count + PicksPerPage - 1) / PicksPerPage);
                _pickPage = Mathf.Clamp(_pickPage, 0, pages - 1);
                page = _pickPage + 1;
                for (var i = 0; i < PicksPerPage; i++)
                {
                    var row = (PickRowView)Picks[i];
                    var at = _pickPage * PicksPerPage + i;
                    if (_note == null && at < all.Count) row.Show(all[at], _maps.Has(all[at].Hash), _getting.Contains(all[at].Id)); else row.Hide();
                }
                _status.text = _note ?? Theme.Plain(_list?.Summary ?? "");
            }
            else
            {
                var scores = _data?.Board?.Rows;
                page = _data?.Board?.Page ?? 1;
                pages = _data?.Board?.Pages ?? 1;
                for (var i = 0; i < _rows.Count; i++)
                {
                    var row = (ScoreRowView)_rows[i];
                    if (scores != null && i < scores.Count) row.Show(scores[i], scores[i].Id == _session.Player?.Id, _session.Accent); else row.Hide();
                }
                _status.text = _note ?? $"{_data?.Board?.Total ?? 0} players";
            }
            _status.color = _note == null ? accent : Color.white;
            _pageText.text = $"{page} / {pages}";
            _prev.interactable = page > 1;
            _more.interactable = page < pages;
        }

        private static void Tab(Button button, bool on, Color accent)
        {
            var label = button.GetComponentInChildren<TextMeshProUGUI>();
            if (label != null) label.color = on ? accent : Theme.Muted;
        }

        private void Turn(int by)
        {
            if (_showNext) { _pickPage += by; Render(); }
            else { _page = Math.Max(1, (_data?.Board?.Page ?? 1) + by); _ = Load(); }
        }

        private void Switch(bool next)
        {
            if (_showNext == next) return;
            _showNext = next;
            _ = Load();
        }

        [UIAction("show-board")] private void ShowBoard() => Switch(false);
        [UIAction("show-next")] private void ShowNext() => Switch(true);
        [UIAction("prev")] private void Prev() => Turn(-1);
        [UIAction("more")] private void More() => Turn(1);

        [UIAction("sign-in")]
        private async void SignIn()
        {
            _login?.Cancel();
            var source = _login = new CancellationTokenSource();
            try
            {
                var ok = await _session.SignIn(text => { if (_ready) _status.text = text; }, source.Token);
                if (!source.IsCancellationRequested && _ready) { _list = null; if (ok) _ = Load(); else _status.text = "That code ran out. Press Sign in again."; }
            }
            catch (Exception e)
            {
                if (source.IsCancellationRequested) return;
                Plugin.Log.Warn($"Sign-in failed: {e.Message}");
                if (_ready) _status.text = e is BoardException ? e.Message : "Could not reach The Challenge Board";
            }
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
            Render();
            _status.text = problem ?? $"Downloaded {Theme.Plain(pick.Name)}";
        }
    }
}

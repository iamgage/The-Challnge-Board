using BeatSaberMarkupLanguage.Attributes;
using BeatSaberMarkupLanguage.ViewControllers;
using TMPro;
using UnityEngine;
using UnityEngine.UI;
using Zenject;

namespace ChallengeBoard.UI
{
    /// <summary>The bar above the leaderboard, tinted with the colour of your Challenge Saber level.</summary>
    internal class PanelView : BSMLResourceViewController
    {
        public override string ResourceName => "ChallengeBoard.UI.PanelView.bsml";

        [Inject] private readonly Session _session = null!;
        [Inject] private readonly Pictures _pictures = null!;
        [UIObject("outer")] private readonly GameObject _outer = null!;
        [UIComponent("strip")] private readonly Image _strip = null!;
        [UIComponent("face")] private readonly Image _face = null!;
        [UIComponent("badge")] private readonly Image _badge = null!;
        [UIComponent("map-badge")] private readonly Image _mapBadge = null!;
        [UIComponent("you")] private readonly TextMeshProUGUI _you = null!;
        [UIComponent("you-sub")] private readonly TextMeshProUGUI _youSub = null!;
        [UIComponent("map")] private readonly TextMeshProUGUI _map = null!;
        [UIComponent("map-sub")] private readonly TextMeshProUGUI _mapSub = null!;
        private PictureSlot _faceSlot = null!, _badgeSlot = null!, _mapSlot = null!;
        private MapBoard? _board;
        private bool _ready;

        [UIAction("#post-parse")]
        private void Parsed()
        {
            _faceSlot = new PictureSlot(_face);
            _badgeSlot = new PictureSlot(_badge);
            _mapSlot = new PictureSlot(_mapBadge);
            _ready = true;
            _session.Changed += Render;
            Render();
        }

        protected override void OnDestroy()
        {
            if (_ready) _session.Changed -= Render;
            _ready = false;
            base.OnDestroy();
        }

        public void ShowMap(MapBoard? board)
        {
            _board = board;
            Render();
        }

        private void Render()
        {
            if (!_ready) return;
            var accent = _session.Accent;
            // a dark version of the level colour, so white text is readable on all of them
            Theme.Paint(_outer, Color.Lerp(new Color(0.03f, 0.03f, 0.05f), accent, 0.38f), 0.95f);
            _strip.color = accent;
            _you.color = _map.color = Color.white;
            _youSub.color = _mapSub.color = new Color(0.88f, 0.9f, 0.95f);

            var p = _session.Player;
            _faceSlot.Show(p == null ? null : _pictures.Face(p.Id));
            _badgeSlot.Show(p?.Lvl == null ? null : _pictures.Badge(p.Lvl.Value));
            _you.text = p == null ? "The Challenge Board" : Theme.Plain(Theme.Short(p.Name, 20));
            _youSub.text = p == null ? _session.Problem ?? (_session.Id > 0 ? "Loading" : "Finding your account")
                : p.Est ? (p.Passes > 0 ? $"About Lvl {p.Lvl}, " : "") + $"not in {_session.Guild?.Small ?? "this guild"} yet"
                : _session.LevelUp ? $"<b>Level up! You are now Lvl {p.Lvl}</b>"
                : p.Next == null ? $"#{p.Rank}, top level reached" : $"#{p.Rank}, one pass from {Theme.Plain(p.Next.Name)}";

            var m = _board?.Map;
            _mapSlot.Show(m?.Lvl == null ? null : _pictures.Badge(m.Lvl.Value));
            _map.text = m != null ? string.Join(", ", m.Cats) : _board == null ? "" : "Not ranked";
            _mapSub.text = m == null ? "" : m.MinAcc > 0 ? $"Pass at {m.MinAcc:0.#}%{(m.Review ? ", reviewed" : "")}" : m.Review ? "Passes are reviewed" : "";
        }
    }
}

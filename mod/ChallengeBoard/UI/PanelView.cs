using BeatSaberMarkupLanguage.Attributes;
using BeatSaberMarkupLanguage.ViewControllers;
using HMUI;
using TMPro;
using UnityEngine;
using Zenject;

namespace ChallengeBoard.UI
{
    /// <summary>The bar above the leaderboard, painted in the colour of your Challenge Saber level.</summary>
    internal class PanelView : BSMLResourceViewController
    {
        public override string ResourceName => "ChallengeBoard.UI.PanelView.bsml";

        [Inject] private readonly Session _session = null!;
        [UIObject("outer")] private readonly GameObject _outer = null!;
        [UIComponent("you")] private readonly TextMeshProUGUI _you = null!;
        [UIComponent("you-sub")] private readonly TextMeshProUGUI _youSub = null!;
        [UIComponent("map")] private readonly TextMeshProUGUI _map = null!;
        [UIComponent("map-sub")] private readonly TextMeshProUGUI _mapSub = null!;
        private MapBoard? _board;
        private bool _ready;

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
            var bg = _outer.GetComponent<ImageView>();
            if (bg != null) bg.color = accent;
            var ink = Theme.Ink(accent);
            _you.color = _map.color = ink;
            _youSub.color = _mapSub.color = new Color(ink.r, ink.g, ink.b, 0.85f);

            var p = _session.Player;
            _you.text = p == null ? "The Challenge Board" : $"<b>Lvl {p.Lvl ?? 0}</b>  {Theme.Plain(p.Name)}";
            _youSub.text = p == null ? _session.Problem ?? "Loading your level" : p.Next == null ? $"#{p.Rank}, top level reached" : $"#{p.Rank}, one pass from {p.Next.Name}";

            var m = _board?.Map;
            _map.text = m == null ? _board == null ? "" : "Not ranked" : $"<b>Lvl {m.Lvl ?? 0}</b> map";
            _mapSub.text = m == null ? _board == null ? "" : "Not a Challenge Saber map" : string.Join(", ", m.Cats) + (m.Review ? ", reviewed passes" : "");
        }
    }
}

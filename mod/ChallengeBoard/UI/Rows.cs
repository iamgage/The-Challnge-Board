using System;
using BeatSaberMarkupLanguage.Attributes;
using HMUI;
using TMPro;
using UnityEngine;
using UnityEngine.UI;

namespace ChallengeBoard.UI
{
    internal class ScoreRowView
    {
        [UIObject("row")] private readonly GameObject _row = null!;
        [UIComponent("rank")] private readonly TextMeshProUGUI _rank = null!;
        [UIComponent("level")] private readonly TextMeshProUGUI _level = null!;
        [UIComponent("name")] private readonly TextMeshProUGUI _name = null!;
        [UIComponent("extra")] private readonly TextMeshProUGUI _extra = null!;
        [UIComponent("acc")] private readonly TextMeshProUGUI _acc = null!;

        public void Hide() => _row.SetActive(false);

        public void Show(ScoreRow s, bool mine, Color accent)
        {
            _row.SetActive(true);
            var bg = _row.GetComponent<ImageView>();
            if (bg != null) bg.color = mine ? new Color(accent.r, accent.g, accent.b, 0.55f) : new Color(0f, 0f, 0f, 0.45f);
            var pass = s.Status == "pass";
            _rank.text = pass ? s.Rank.ToString() : "-";
            _level.text = s.Lvl == null ? "" : $"<b>{s.Lvl}</b>";
            _level.color = Theme.Text(Theme.Parse(s.Color));
            _name.text = Theme.Plain(s.Name) + (s.Status == "pending" ? " <size=75%>in review</size>" : pass ? "" : " <size=75%>no pass</size>");
            _name.color = pass ? Color.white : Theme.Muted;
            _extra.text = (s.Mods.Length > 0 ? s.Mods + "  " : "") + (s.Fc ? "FC" : s.Miss + "x");
            _extra.color = Theme.Muted;
            _acc.text = s.Acc == null ? s.Score.ToString("N0") : s.Acc.Value.ToString("F2") + "%";
        }
    }

    internal class PickRowView
    {
        [UIObject("row")] private readonly GameObject _row = null!;
        [UIComponent("level")] private readonly TextMeshProUGUI _level = null!;
        [UIComponent("name")] private readonly TextMeshProUGUI _name = null!;
        [UIComponent("why")] private readonly TextMeshProUGUI _why = null!;
        [UIComponent("chance")] private readonly TextMeshProUGUI _chance = null!;
        [UIComponent("get")] private readonly Button _get = null!;
        private readonly Action<Pick> _onGet;
        private Pick? _pick;

        public PickRowView(Action<Pick> onGet) => _onGet = onGet;

        [UIAction("get")] private void Get() { if (_pick != null) _onGet(_pick); }

        public void Hide() => _row.SetActive(false);

        public void Show(Pick p, bool installed, bool busy)
        {
            _pick = p;
            _row.SetActive(true);
            var bg = _row.GetComponent<ImageView>();
            if (bg != null) bg.color = new Color(0f, 0f, 0f, 0.45f);
            _level.text = $"<b>{p.Lvl}</b>";
            _level.color = Theme.Text(Theme.Parse(p.Color));
            _name.text = Theme.Plain(p.Name) + $"  <size=80%><color=#9aa3ba>{(p.Diff == "ExpertPlus" ? "Expert+" : p.Diff)}, {string.Join("/", p.Cats)}</color></size>";
            _why.text = Theme.Plain(p.Why);
            _why.color = new Color(0.8f, 0.83f, 0.9f);
            _chance.text = $"~{p.Chance}% chance";
            _chance.color = Theme.Muted;
            _get.interactable = !installed && !busy;
            var label = _get.GetComponentInChildren<TextMeshProUGUI>();
            if (label != null) label.text = installed ? "Installed" : busy ? "Getting" : "Get map";
        }
    }
}

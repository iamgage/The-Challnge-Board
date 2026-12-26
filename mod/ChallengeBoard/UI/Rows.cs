using System;
using BeatSaberMarkupLanguage.Attributes;
using BeatSaberMarkupLanguage.Components;
using TMPro;
using UnityEngine;
using UnityEngine.UI;

namespace ChallengeBoard.UI
{
    /// <summary>One category button. Which category it is depends on the guild.</summary>
    internal class CatView
    {
        [UIObject("cat-slot")] private readonly GameObject _slot = null!;
        [UIComponent("cat")] private readonly ClickableText _text = null!;
        private readonly Action<string> _onPick;
        private string _id = "";

        public CatView(Action<string> onPick) => _onPick = onPick;

        [UIAction("pick")] private void Pick() => _onPick(_id);

        public void Show(Category? cat, bool on, Color accent)
        {
            _slot.SetActive(cat != null);
            if (cat == null) return;
            _id = cat.Id;
            var name = Theme.Plain(Theme.Short(cat.Name, 9));
            Theme.Put(_text, on ? $"<b>{name}</b>" : name);
            _text.DefaultColor = on ? accent : Theme.Muted;
        }
    }

    internal class GuildView
    {
        [UIObject("slot")] private readonly GameObject _slot = null!;
        [UIComponent("logo")] private readonly Image _logo = null!;
        [UIComponent("name")] private readonly ClickableText _text = null!;
        private readonly Pictures _pictures;
        private readonly Action<GuildInfo> _onPick;
        private PictureSlot? _logoSlot;
        private GuildInfo? _guild;

        public GuildView(Pictures pictures, Action<GuildInfo> onPick)
        {
            _pictures = pictures;
            _onPick = onPick;
        }

        [UIAction("pick")] private void Pick() { if (_guild != null) _onPick(_guild); }

        public void Show(GuildInfo? guild, bool on, Color accent)
        {
            _slot.SetActive(guild != null);
            _guild = guild;
            if (guild == null) return;
            (_logoSlot ??= new PictureSlot(_logo)).Show(_pictures.Logo(guild.Id));
            var name = Theme.Plain(Theme.Short(guild.Name, 22));
            Theme.Put(_text, on ? $"<b>{name}</b>" : name);
            _text.DefaultColor = on ? accent : Color.white;
        }
    }

    internal class PlaylistRowView
    {
        [UIObject("row")] private readonly GameObject _row = null!;
        [UIComponent("badge")] private readonly Image _badge = null!;
        [UIComponent("name")] private readonly TextMeshProUGUI _name = null!;
        [UIComponent("count")] private readonly TextMeshProUGUI _count = null!;
        [UIComponent("all")] private readonly Button _all = null!;
        [UIComponent("unpassed")] private readonly Button _unpassed = null!;
        private readonly Pictures _pictures;
        private readonly Action<LevelInfo, bool> _onGet;
        private PictureSlot? _badgeSlot;
        private LevelInfo? _level;

        public PlaylistRowView(Pictures pictures, Action<LevelInfo, bool> onGet)
        {
            _pictures = pictures;
            _onGet = onGet;
        }

        [UIAction("get-all")] private void GetAll() { if (_level != null) _onGet(_level, false); }
        [UIAction("get-unpassed")] private void GetUnpassed() { if (_level != null) _onGet(_level, true); }

        public void Hide() => _row.SetActive(false);

        public void Show(LevelInfo level, bool next, bool canFilter, bool hasAll, bool hasUnpassed, bool busy, Color accent)
        {
            _level = level;
            _row.SetActive(true);
            Theme.Paint(_row, next ? Color.Lerp(Color.black, accent, 0.45f) : new Color(0.04f, 0.04f, 0.06f), next ? 0.9f : 0.65f);
            (_badgeSlot ??= new PictureSlot(_badge)).Show(_pictures.Badge(level.Order));
            Theme.Put(_name, Theme.Plain(level.Name) + (next ? " <size=75%>your next</size>" : ""));
            Theme.Put(_count, $"{level.Total:N0} maps");
            _count.color = next ? new Color(0.88f, 0.9f, 0.95f) : Theme.Muted;
            _all.interactable = _unpassed.interactable = !busy;
            _unpassed.gameObject.SetActive(canFilter);
            Label(_all, hasAll ? "Update all" : "Get all");
            Label(_unpassed, hasUnpassed ? "Update unpassed" : "Get unpassed");
        }

        private static void Label(Button button, string text)
        {
            var label = button.GetComponentInChildren<TextMeshProUGUI>();
            if (label != null) Theme.Put(label, text);
        }
    }

    internal class PageView
    {
        [UIObject("slot")] private readonly GameObject _slot = null!;
        [UIComponent("number")] private readonly ClickableText _text = null!;
        private readonly Action<int> _onGo;
        private int _page;

        public PageView(Action<int> onGo) => _onGo = onGo;

        [UIAction("go")] private void Go() { if (_page > 0) _onGo(_page); }

        public void Show(int page, bool on, Color accent)
        {
            _slot.SetActive(page > 0);
            _page = on ? 0 : page;
            Theme.Put(_text, page == 0 ? "" : on ? $"<b>{page}</b>" : page.ToString());
            _text.DefaultColor = on ? accent : Theme.Muted;
        }
    }

    internal class ScoreRowView
    {
        [UIObject("row")] private readonly GameObject _row = null!;
        [UIComponent("rank")] private readonly TextMeshProUGUI _rank = null!;
        [UIComponent("face")] private readonly Image _face = null!;
        [UIComponent("badge")] private readonly Image _badge = null!;
        [UIComponent("name")] private readonly ClickableText _name = null!;
        [UIComponent("extra")] private readonly TextMeshProUGUI _extra = null!;
        [UIComponent("acc")] private readonly TextMeshProUGUI _acc = null!;
        private readonly Pictures _pictures;
        private readonly Action<ScoreRow?, PlayerRow?> _onOpen;
        private PictureSlot? _faceSlot, _badgeSlot;
        private ScoreRow? _score;
        private PlayerRow? _player;

        public ScoreRowView(Pictures pictures, Action<ScoreRow?, PlayerRow?> onOpen)
        {
            _pictures = pictures;
            _onOpen = onOpen;
        }

        [UIAction("open")] private void Open() => _onOpen(_score, _player);

        public void Hide() => _row.SetActive(false);

        private void Base(int id, int? level, bool mine, Color accent)
        {
            _row.SetActive(true);
            Theme.Paint(_row, mine ? Color.Lerp(Color.black, accent, 0.45f) : new Color(0.04f, 0.04f, 0.06f), mine ? 0.9f : 0.65f);
            (_faceSlot ??= new PictureSlot(_face)).Show(_pictures.Face(id));
            (_badgeSlot ??= new PictureSlot(_badge)).Show(level is > 0 ? _pictures.Badge(level.Value) : null);
            _rank.color = _acc.color = Color.white;
            _extra.color = mine ? new Color(0.88f, 0.9f, 0.95f) : Theme.Muted;
        }

        public void Show(ScoreRow s, bool mine, Color accent)
        {
            _score = s;
            _player = null;
            Base(s.Id, s.Lvl, mine, accent);
            var pass = s.Status == "pass";
            Theme.Put(_rank, pass && s.Rank > 0 ? s.Rank.ToString() : "-");
            Theme.Put(_name, Theme.Plain(Theme.Short(s.Name, s.Cheese || !pass ? 17 : 24)) + (s.Cheese ? " <size=75%><color=#ffb454>cheesed</color></size>" : s.Status == "pending" ? " <size=75%>in review</size>" : pass ? "" : " <size=75%>no pass</size>"));
            _name.DefaultColor = pass || mine ? Color.white : Theme.Muted;
            Theme.Put(_extra, (s.Mods.Length > 0 ? s.Mods + "  " : "") + (s.Fc ? "<color=#ffd75e>FC</color>" : s.Miss + " miss"));
            Theme.Put(_acc, s.Acc == null ? s.Score.ToString("N0") : s.Acc.Value.ToString("F2") + "%");
        }

        public void Show(PlayerRow p, bool mine, Color accent)
        {
            _score = null;
            _player = p;
            Base(p.Id, p.Lvl, mine, accent);
            Theme.Put(_rank, p.Rank.ToString());
            Theme.Put(_name, Theme.Plain(Theme.Short(p.Name, 24)));
            _name.DefaultColor = Color.white;
            Theme.Put(_extra, $"{p.Passes:N0} passes");
            Theme.Put(_acc, $"{p.Points:N0}");
        }
    }

    internal class PickRowView
    {
        [UIObject("row")] private readonly GameObject _row = null!;
        [UIComponent("cover")] private readonly Image _cover = null!;
        [UIComponent("badge")] private readonly Image _badge = null!;
        [UIComponent("name")] private readonly TextMeshProUGUI _name = null!;
        [UIComponent("about")] private readonly TextMeshProUGUI _about = null!;
        [UIComponent("why")] private readonly TextMeshProUGUI _why = null!;
        [UIComponent("chance")] private readonly TextMeshProUGUI _chance = null!;
        [UIComponent("skip")] private readonly ClickableText _skip = null!;
        [UIComponent("get")] private readonly Button _get = null!;
        private readonly Pictures _pictures;
        private readonly Action<Pick> _onPress, _onSkip;
        private PictureSlot? _coverSlot, _badgeSlot;
        private Pick? _pick;

        public PickRowView(Pictures pictures, Action<Pick> onPress, Action<Pick> onSkip)
        {
            _pictures = pictures;
            _onPress = onPress;
            _onSkip = onSkip;
        }

        [UIAction("get")] private void Get() { if (_pick != null) _onPress(_pick); }

        [UIAction("skip")] private void Skip() { if (_pick != null) _onSkip(_pick); }

        public void Hide() => _row.SetActive(false);

        public void Show(Pick p, bool installed, bool busy)
        {
            _pick = p;
            _row.SetActive(true);
            Theme.Paint(_row, new Color(0.04f, 0.04f, 0.06f), 0.65f);
            (_coverSlot ??= new PictureSlot(_cover)).Show(_pictures.Cover(p.Hash));
            (_badgeSlot ??= new PictureSlot(_badge)).Show(p.Lvl is > 0 ? _pictures.Badge(p.Lvl.Value) : null);
            Theme.Put(_name, Theme.Plain(Theme.Short(p.Name, 36)));
            Theme.Put(_about, $"{Theme.Diff(p.Diff)}, {string.Join("/", p.Cats)}, by {Theme.Plain(Theme.Short(p.Mapper, 26))}");
            _about.color = Theme.Muted;
            Theme.Put(_why, Theme.Plain(p.Why));
            _why.color = new Color(0.8f, 0.83f, 0.9f);
            Theme.Put(_chance, $"~{p.Chance}%");
            _chance.color = _skip.DefaultColor = Theme.Muted;
            _get.interactable = !busy;
            var label = _get.GetComponentInChildren<TextMeshProUGUI>();
            if (label != null) label.text = busy ? "Getting" : installed ? "Go to map" : "Get map";
        }
    }
}

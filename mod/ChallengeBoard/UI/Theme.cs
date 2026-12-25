using BeatSaberMarkupLanguage.Components;
using TMPro;
using UnityEngine;

namespace ChallengeBoard.UI
{
    internal static class Theme
    {
        public static readonly Color Muted = new(0.6f, 0.64f, 0.73f);

        public static Color Parse(string? hex) => ColorUtility.TryParseHtmlString(hex ?? "", out var c) ? c : Muted;

        private static float Light(Color c) => 0.2126f * c.linear.r + 0.7152f * c.linear.g + 0.0722f * c.linear.b;

        /// <summary>Lifts very dark level colours so they stay readable as text.</summary>
        public static Color Text(Color c) => Light(c) < 0.18f ? Color.Lerp(c, Color.white, 0.4f) : c;

        /// <summary>Paints a rounded background. The game's own gradient has to be switched off first or the colour does not show.</summary>
        public static void Paint(GameObject target, Color color, float alpha)
        {
            var bg = target.GetComponent<Backgroundable>();
            if (bg == null || bg.Background == null) return;
            bg.ApplyColor(color);
            bg.ApplyAlpha(alpha);
        }

        /// <summary>Sets text and redraws it straight away. Rows are reused, and one that keeps its old text shows the wrong name.</summary>
        public static void Put(TMP_Text target, string value)
        {
            target.text = value;
            if (target.isActiveAndEnabled) target.ForceMeshUpdate(true, true);
        }

        public static string Short(string s, int max) => s.Length <= max ? s : s.Substring(0, max - 2).TrimEnd() + "..";

        public static string Diff(string diff) => diff == "ExpertPlus" ? "Expert+" : diff;

        /// <summary>Player and song names are typed by other people, so stop them from adding text formatting.</summary>
        public static string Plain(string s) => s.Replace("<", "<\u200B");
    }
}

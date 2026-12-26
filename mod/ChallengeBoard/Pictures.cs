using System;
using System.Collections.Generic;
using System.Net;
using System.Net.Http;
using System.Threading.Tasks;
using UnityEngine;
using UnityEngine.UI;

namespace ChallengeBoard
{
    /// <summary>Profile pictures, level badges and song covers, each downloaded once and kept until the game closes.</summary>
    internal class Pictures : IDisposable
    {
        private const int MaxBytes = 3_000_000;

        private readonly HttpClient _http = new() { Timeout = TimeSpan.FromSeconds(20) };
        private readonly Dictionary<string, Task<Sprite?>> _cache = new();
        private readonly BoardApi _api;

        public Pictures(BoardApi api)
        {
            _api = api;
            _http.DefaultRequestHeaders.UserAgent.ParseAdd("ChallengeBoardMod/0.6.1");
            ServicePointManager.FindServicePoint(new Uri(api.Site)).ConnectionLimit = 8;
        }

        public void Dispose() => _http.Dispose();

        public Task<Sprite?> Face(int player) => Get($"{_api.Site}/pfp/{player}", 0.5f);
        public Task<Sprite?> Badge(int level) => Get($"{_api.Site}/badge/{level}?png&g={_api.Guild}", _api.Guild == 1 ? 0f : 0.16f);
        public Task<Sprite?> Logo(int guild) => Get($"{_api.Site}/logo/{guild}?png", 0.16f);
        public Task<Sprite?> Cover(string hash) => Get($"https://cdn.beatsaver.com/{hash.ToLowerInvariant()}.jpg", 0.12f);

        private Task<Sprite?> Get(string url, float round)
        {
            if (_cache.TryGetValue(url, out var known) && !(known.IsCompleted && known.Result == null)) return known;
            return _cache[url] = Load(url, round);
        }

        private async Task<Sprite?> Load(string url, float round)
        {
            try
            {
                var bytes = await _http.GetByteArrayAsync(url);
                if (bytes.Length > MaxBytes) return null;
                var raw = new Texture2D(2, 2);
                if (!raw.LoadImage(bytes)) { UnityEngine.Object.Destroy(raw); return null; }
                int w = raw.width, h = raw.height;
                var pixels = raw.GetPixels32();
                UnityEngine.Object.Destroy(raw);
                if (round > 0f) Round(pixels, w, h, Mathf.Min(w, h) * round);
                var texture = new Texture2D(w, h, TextureFormat.RGBA32, true) { wrapMode = TextureWrapMode.Clamp, filterMode = FilterMode.Trilinear };
                texture.SetPixels32(pixels);
                texture.Apply(true, true);
                return Sprite.Create(texture, new Rect(0, 0, w, h), new Vector2(0.5f, 0.5f), 100f, 0, SpriteMeshType.FullRect);
            }
            catch (Exception e)
            {
                Plugin.Log.Debug($"No picture from {url}: {e.Message}");
                return null;
            }
        }

        private static void Round(Color32[] pixels, int w, int h, float radius)
        {
            for (var y = 0; y < h; y++)
            for (var x = 0; x < w; x++)
            {
                var dx = Mathf.Max(radius - x - 0.5f, x + 0.5f - (w - radius), 0f);
                var dy = Mathf.Max(radius - y - 0.5f, y + 0.5f - (h - radius), 0f);
                if (dx <= 0f || dy <= 0f) continue;
                var cover = Mathf.Clamp01(radius - Mathf.Sqrt(dx * dx + dy * dy) + 0.5f);
                var i = y * w + x;
                pixels[i].a = (byte)(pixels[i].a * cover);
            }
        }
    }

    /// <summary>One image on screen. Rows are reused, so a late picture must not land on the wrong player.</summary>
    internal class PictureSlot
    {
        private readonly Image _image;
        private Task<Sprite?>? _wanted;

        public PictureSlot(Image image)
        {
            _image = image;
            _image.color = Color.clear;
        }

        public async void Show(Task<Sprite?>? picture)
        {
            if (_wanted == picture && picture != null) return;
            _wanted = picture;
            _image.color = Color.clear;
            if (picture == null) return;
            var sprite = await picture;
            if (_wanted != picture || _image == null) return;
            if (sprite == null) { _wanted = null; return; }
            _image.sprite = sprite;
            _image.color = Color.white;
        }
    }
}

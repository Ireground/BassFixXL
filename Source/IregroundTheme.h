#pragma once
#include <JuceHeader.h>

// =============================================================================
// Ireground shared theme (same file in every Ireground plugin).
//
// Three skins (Midnight / Silver / Cobalt) plus the VerseCut-style adjusters:
// brightness, accent colour, background tint and tint strength. Each skin keeps its
// own adjustments. Everything is saved in one file, so changing the theme in one
// plugin changes it in all of them (open windows follow within about a second).
//   %APPDATA%/Ireground/PluginTheme.json   (full theme)
//   %APPDATA%/Ireground/PluginSkin.txt     (skin name only, read by older builds)
// Cobalt replaces the old Crimson skin: a saved "Crimson" choice opens as Cobalt.
// Drawing only: no effect on audio or CPU.
// =============================================================================
namespace ith
{
    using juce::Colour;

    struct TintSwatch { float hue, sat; const char* name; };
    inline const TintSwatch tints[] = {
        { 0, 0, "Grey" }, { 211, 32, "Blue" }, { 212, 14, "Slate" }, { 30, 30, "Warm" }, { 140, 22, "Green" },
        { 265, 28, "Purple" }, { 345, 28, "Rose" }, { 45, 35, "Sand" }, { 357, 70, "Red" }, { 213, 69, "Cobalt" } };
    constexpr int numTints = 10;

    inline const juce::uint32 accents[] = { 0xff5ab4e8, 0xff4cc9b0, 0xff6fd08c, 0xffb08cf0, 0xffe86aa8, 0xfff0784a, 0xffff5f55, 0xfff0a030 };
    constexpr int numAccents = 8;

    // knob looks: 0 = dark gradient, 1 = black (tape machine), 3 = chrome with orange arc (Cobalt)
    // style: 0 = flat panels, 1 = Cobalt (brushed-metal panels, speaker-grille texture, LED meters)
    struct SkinDef { const char* name; float bright; juce::uint32 accent; int tint; juce::uint32 highlight; int knobStyle; float shadow; int style; };
    inline const SkinDef skins[] = {
        { "Midnight", 0.85f, 0xff5ab4e8, 1, 0xfff2c14e, 0, 0.50f, 0 },
        { "Silver",   0.05f, 0xff5ab4e8, 2, 0xff7c62d8, 1, 0.22f, 0 },
        { "Cobalt",   0.60f, 0xfff0a030, 9, 0xff3fd8ff, 3, 0.55f, 1 },
    };
    constexpr int numSkins = 3;

    struct Adjust { float bright; Colour accent; int tint; float tintStrength; };

    struct State
    {
        int skin = 0;
        Adjust adj[numSkins];
        State() { for (int i = 0; i < numSkins; ++i) adj[i] = defaults (i); }
        static Adjust defaults (int i) { const auto& s = skins[i]; return { s.bright, Colour (s.accent), s.tint, 1.0f }; }
        Adjust& cur() { return adj[skin]; }
    };

    struct Palette
    {
        bool dark = true;
        Colour bgTop, bg, panel, inset, inset2, line, track, beat, text, label, hover, accent, highlight,
               knobTop, knobBottom, knobFace, knobPointer, teal, purple, green, orange, red,
               title, value;          // section titles and value readouts
        float shadow = 0.5f;
        int knobStyle = 0;
        int style = 0;
        int version = 0;   // bumps on every change, so editors know when to repaint
    };

    inline State& state()     { static State s; return s; }
    inline Palette& palette() { static Palette p; return p; }

    // text/icon colour that reads well on top of a filled colour
    inline Colour onColour (Colour fill) { return fill.getPerceivedBrightness() > 0.6f ? Colour (0xff10161d) : Colour (0xfffafbfc); }

    inline Colour hsl (float h, float s, float l)
    {
        return Colour::fromHSL (h / 360.0f, juce::jlimit (0.0f, 1.0f, s / 100.0f), juce::jlimit (0.0f, 1.0f, l / 100.0f), 1.0f);
    }

    inline void rebuild()
    {
        auto& st = state(); auto& p = palette();
        const auto& sk = skins[st.skin];
        const auto& a = st.adj[st.skin];
        const float b = juce::jlimit (0.0f, 1.0f, a.bright);
        const auto& t = tints[juce::jlimit (0, numTints - 1, a.tint)];
        const float h = t.hue, ts = t.sat * juce::jlimit (0.0f, 1.0f, a.tintStrength);
        p.style = sk.style;

        if (sk.style == 1)
        {
            // ---- Cobalt: rich blue background, near-black brushed-metal modules,
            // amber titles/readouts, white labels, chrome knobs with an orange arc.
            p.dark = true;
            const float lc = juce::jlimit (8.0f, 60.0f, 38.0f - 40.0f * (b - 0.6f));
            p.bgTop  = hsl (h, ts,        lc);              // centre of the window
            p.bg     = hsl (h, ts * 1.05f, lc * 0.42f);     // darker navy toward the edges
            p.panel  = hsl (h, std::min (ts, 10.0f), 8.5f);
            p.inset  = hsl (h, std::min (ts, 14.0f), 5.0f);
            p.inset2 = hsl (h, std::min (ts, 12.0f), 14.0f);
            p.hover  = hsl (h, std::min (ts, 12.0f), 17.0f);
            p.line   = hsl (h, std::min (ts, 10.0f), 22.0f);
            p.track  = hsl (h, std::min (ts, 8.0f), 24.0f);
            p.beat   = hsl (h, std::min (ts, 8.0f), 18.0f);
            p.text   = Colour (0xfff4f5f7);
            p.label  = Colour (0xffe6e8ec);
            p.accent = a.accent;
            p.highlight = Colour (sk.highlight);
            p.title  = a.accent;
            p.value  = a.accent.brighter (0.15f);
            p.teal   = Colour (0xff3fd8ff);
            p.purple = Colour (0xffb08cf0);
            p.green  = Colour (0xff59d65e);
            p.orange = Colour (0xfff0a030);
            p.red    = Colour (0xffff4a3a);
            p.knobStyle = 3;
            p.shadow = sk.shadow;
            p.knobTop = Colour (0xfff2f4f7); p.knobBottom = Colour (0xff8a9099); p.knobFace = Colour (0xffd7dbe1); p.knobPointer = Colour (0xff15171a);
            ++p.version;
            return;
        }

        p.dark = b >= 0.5f;
        // lightness per role: dark-side values are Midnight's at its default brightness,
        // light-side values are the Silver look; brightness slides them darker/lighter.
        const float off = p.dark ? 14.0f - 40.0f * (b - 0.5f) : -36.0f * b;
        auto L = [&] (float dark, float light) { return (p.dark ? dark : light) + off; };
        p.bgTop  = hsl (h, ts,        L (19, 94));
        p.bg     = hsl (h, ts * 1.1f, L (10, 82));
        p.panel  = hsl (h, ts * 1.15f, L (9, 97));
        p.inset  = hsl (h, ts,        L (13, 92));
        p.inset2 = hsl (h, ts,        L (19, 86));
        p.hover  = hsl (h, ts,        L (16, 90));
        p.line   = hsl (h, ts * 0.9f, L (23, 78));
        p.track  = hsl (h, ts * 0.75f, L (30, 76));
        p.beat   = hsl (h, ts * 0.75f, L (28, 72));
        p.text   = p.dark ? hsl (h, std::min (ts, 30.0f), 93) : hsl (h, std::min (ts, 20.0f), 17);
        p.label  = p.dark ? hsl (h, std::min (ts, 22.0f), 62) : hsl (h, std::min (ts, 14.0f), 42);

        // accent and the other section colours: darker on light backgrounds so they stay readable
        auto fit = [&] (Colour c)
        {
            if (p.dark) return c;
            return Colour::fromHSL (c.getHue(), std::min (1.0f, c.getSaturation() * 0.95f), std::min (c.getLightness(), 0.48f), 1.0f);
        };
        p.accent    = fit (a.accent);
        p.highlight = fit (Colour (sk.highlight));
        p.teal   = fit (Colour (0xff4cc9b0));
        p.purple = fit (Colour (0xffb08cf0));
        p.green  = fit (Colour (0xff6fd08c));
        p.orange = fit (Colour (0xfff0a04e));
        p.red    = fit (Colour (0xffe8615a));
        p.title  = p.label;
        p.value  = p.text;

        p.knobStyle = sk.knobStyle;
        p.shadow = sk.shadow;
        switch (sk.knobStyle)
        {
            case 1:  p.knobTop = Colour (0xff3d4046); p.knobBottom = Colour (0xff0e0f11); p.knobFace = Colour (0xff17181b); p.knobPointer = juce::Colours::white; break;
            default: p.knobTop = hsl (h, ts * 0.7f, 30); p.knobBottom = hsl (h, ts * 0.9f, 13); p.knobFace = hsl (h, ts, 11); p.knobPointer = juce::Colours::white; break;
        }
        ++p.version;
    }

    // ---- shared file
    inline juce::File folder() { return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Ireground"); }
    inline juce::File themeFile() { return folder().getChildFile ("PluginTheme.json"); }
    inline juce::File skinFile()  { return folder().getChildFile ("PluginSkin.txt"); }

    inline juce::Time& loadedTime() { static juce::Time t; return t; }

    inline void save()
    {
        auto& st = state();
        // keep entries this build does not know about (e.g. skins added in newer plugins)
        auto old = juce::JSON::parse (themeFile());
        auto* root = new juce::DynamicObject();
        if (auto* o = old.getDynamicObject()) for (auto& prop : o->getProperties()) root->setProperty (prop.name, prop.value);
        root->setProperty ("skin", skins[st.skin].name);
        auto* per = new juce::DynamicObject();
        if (auto* o = old["skins"].getDynamicObject()) for (auto& prop : o->getProperties()) per->setProperty (prop.name, prop.value);
        for (int i = 0; i < numSkins; ++i)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("bright", st.adj[i].bright);
            o->setProperty ("accent", st.adj[i].accent.toDisplayString (false));
            o->setProperty ("tint", st.adj[i].tint);
            o->setProperty ("tintStrength", st.adj[i].tintStrength);
            per->setProperty (skins[i].name, juce::var (o));
        }
        root->setProperty ("skins", juce::var (per));
        folder().createDirectory();
        themeFile().replaceWithText (juce::JSON::toString (juce::var (root)));
        skinFile().replaceWithText (skins[st.skin].name);
        loadedTime() = juce::jmax (themeFile().getLastModificationTime(), skinFile().getLastModificationTime());
    }

    inline int skinIndex (const juce::String& name)
    {
        if (name.trim().equalsIgnoreCase ("Crimson")) return 2;   // Crimson was replaced by Cobalt
        for (int i = 0; i < numSkins; ++i) if (name.trim().equalsIgnoreCase (skins[i].name)) return i;
        return -1;
    }

    inline void load()
    {
        auto& st = state();
        st = State();
        const auto v = juce::JSON::parse (themeFile());
        if (v.isObject())
        {
            st.skin = juce::jmax (0, skinIndex (v["skin"].toString()));
            for (int i = 0; i < numSkins; ++i)
            {
                const auto o = v["skins"][skins[i].name];
                if (! o.isObject()) continue;
                auto& a = st.adj[i];
                if (o.hasProperty ("bright"))       a.bright = juce::jlimit (0.0f, 1.0f, (float) o["bright"]);
                if (o.hasProperty ("accent"))       a.accent = Colour::fromString (o["accent"].toString()).withAlpha (1.0f);
                if (o.hasProperty ("tint"))         a.tint = juce::jlimit (0, numTints - 1, (int) o["tint"]);
                if (o.hasProperty ("tintStrength")) a.tintStrength = juce::jlimit (0.0f, 1.0f, (float) o["tintStrength"]);
            }
        }
        // a skin picked in an older plugin build (skin file newer than the theme file) wins
        const auto sf = skinFile();
        if (sf.existsAsFile() && sf.getLastModificationTime() > themeFile().getLastModificationTime() + juce::RelativeTime::seconds (1))
            if (int i = skinIndex (sf.loadFileAsString()); i >= 0) st.skin = i;
        loadedTime() = juce::jmax (themeFile().getLastModificationTime(), sf.getLastModificationTime());
        rebuild();
    }

    // call about once a second from an editor's timer; true if the theme changed
    inline bool poll()
    {
        const auto t = juce::jmax (themeFile().getLastModificationTime(), skinFile().getLastModificationTime());
        if (t == loadedTime()) return false;
        load();
        return true;
    }

    inline void ensureLoaded() { static bool done = false; if (! done) { done = true; load(); } }
}

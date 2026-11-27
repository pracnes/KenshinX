#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_graphics/juce_graphics.h>

// Paleta: tinta sumi + papel washi + carmesi (era Meiji, katana)
//         jade + dorado (aventura, aura "Nen", licencia de cazador)
namespace Kx
{
    inline const juce::Colour ink         { 0xff0b0b0e };
    inline const juce::Colour wine        { 0xff1d0b10 };
    inline const juce::Colour inkSoft     { 0xff17141a };
    inline const juce::Colour paper       { 0xffeadfc4 };
    inline const juce::Colour paperDark   { 0xffcdbb93 };
    inline const juce::Colour crimson     { 0xffc1121f };
    inline const juce::Colour crimsonDark { 0xff7d0b14 };
    inline const juce::Colour jade        { 0xff1fbf7a };
    inline const juce::Colour gold        { 0xffe3b23c };
    inline const juce::Colour goldDim     { 0xff9c7a24 };

    inline juce::Font font (float height)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultSansSerifFontName(), height, juce::Font::bold));
    }

    inline juce::Font serif (float height)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultSerifFontName(), height, juce::Font::bold));
    }

    // Tajo de katana: forma de lente que se afila en las puntas.
    // "thickness" = grosor maximo en el centro.
    inline juce::Path slash (juce::Point<float> a, juce::Point<float> b, float thickness)
    {
        juce::Path p;
        const auto d = b - a;
        const float len = std::sqrt (d.x * d.x + d.y * d.y);
        if (len < 1.0f) return p;

        const juce::Point<float> n (-d.y / len * thickness, d.x / len * thickness);
        const juce::Point<float> m ((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);

        p.startNewSubPath (a);
        p.quadraticTo (m + n, b);
        p.quadraticTo (m - n, a);
        p.closeSubPath();
        return p;
    }
}

class KenshinLookAndFeel : public juce::LookAndFeel_V4
{
public:
    KenshinLookAndFeel()
    {
        using namespace juce;
        setColour (TextButton::buttonColourId, Kx::inkSoft);
        setColour (TextButton::buttonOnColourId, Kx::crimson);
        setColour (TextButton::textColourOffId, Kx::paper);
        setColour (TextButton::textColourOnId, Kx::paper);
        setColour (ToggleButton::textColourId, Kx::paper);
        setColour (Label::textColourId, Kx::paper);
        setColour (Slider::textBoxTextColourId, Kx::gold);
        setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
        setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour (Slider::textBoxHighlightColourId, Kx::crimson.withAlpha (0.5f));
        setColour (ScrollBar::thumbColourId, Kx::crimson);
        setColour (ScrollBar::trackColourId, Kx::paperDark);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int) override { return Kx::font (12.5f); }
    juce::Font getLabelFont (juce::Label&) override               { return Kx::font (12.0f); }

    // Botones normales: placa de tinta con esquina cortada y borde dorado.
    // Con la propiedad "plate" (pads): placa de papel tipo credencial.
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg,
                               bool over, bool down) override
    {
        using namespace juce;
        auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        const float c = jmin (7.0f, r.getHeight() * 0.3f);
        const float fade = b.isEnabled() ? 1.0f : 0.35f;
        const bool plate = (bool) b.getProperties()["plate"];

        Path p;
        p.startNewSubPath (r.getX(), r.getY());
        p.lineTo (r.getRight() - c, r.getY());
        p.lineTo (r.getRight(), r.getY() + c);   // corte diagonal tipo tajo
        p.lineTo (r.getRight(), r.getBottom());
        p.lineTo (r.getX(), r.getBottom());
        p.closeSubPath();

        if (plate)
        {
            Colour fill = down ? bg.darker (0.3f) : (over ? bg.brighter (0.15f) : bg);
            g.setColour (fill.withAlpha (fade));
            g.fillPath (p);
            g.setColour (Kx::ink.withAlpha (fade));
            g.strokePath (p, PathStrokeType (2.0f));
            g.setColour (fill.darker (0.4f).withAlpha (0.5f * fade));
            g.drawRect (r.reduced (4.0f), 1.0f);
        }
        else
        {
            Colour fill = down ? Kx::crimson : (over ? Kx::crimsonDark : bg);
            g.setColour (fill.withAlpha (fade));
            g.fillPath (p);
            g.setColour ((over || down ? Kx::gold : Kx::goldDim).withAlpha (fade));
            g.strokePath (p, PathStrokeType (1.5f));
        }
    }

    // Knob: arco jade (aura) + anillo carmesi + aguja dorada
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override
    {
        using namespace juce;
        auto bounds = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
        const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto c = bounds.getCentre();
        const float angle = startAngle + pos * (endAngle - startAngle);
        const float arcR = radius - 3.0f;

        Path track;
        track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (Kx::goldDim.withAlpha (0.3f));
        g.strokePath (track, PathStrokeType (5.0f));

        Path val;
        val.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, angle, true);
        g.setColour (Kx::jade.withAlpha (0.25f));
        g.strokePath (val, PathStrokeType (10.0f));
        g.setColour (Kx::jade);
        g.strokePath (val, PathStrokeType (4.0f));

        const float r2 = radius * 0.62f;
        g.setColour (Kx::ink);
        g.fillEllipse (c.x - r2, c.y - r2, r2 * 2.0f, r2 * 2.0f);
        g.setColour (Kx::crimson);
        g.drawEllipse (c.x - r2, c.y - r2, r2 * 2.0f, r2 * 2.0f, 2.0f);

        Path pointer;
        pointer.addRectangle (-1.5f, -r2, 3.0f, r2 * 0.5f);
        g.setColour (Kx::gold);
        g.fillPath (pointer, AffineTransform::rotation (angle).translated (c.x, c.y));
    }

    // Slider horizontal: riel dorado tenue, relleno carmesi, perilla dorada
    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float, float, juce::Slider::SliderStyle, juce::Slider&) override
    {
        using namespace juce;
        const float cy = (float) y + (float) height * 0.5f;
        g.setColour (Kx::goldDim.withAlpha (0.35f));
        g.fillRect (Rectangle<float> ((float) x, cy - 2.0f, (float) width, 4.0f));
        g.setColour (Kx::crimson);
        g.fillRect (Rectangle<float> ((float) x, cy - 2.0f, sliderPos - (float) x, 4.0f));

        Rectangle<float> thumb (sliderPos - 4.0f, cy - 9.0f, 8.0f, 18.0f);
        g.setColour (Kx::gold);
        g.fillRect (thumb);
        g.setColour (Kx::ink);
        g.drawRect (thumb, 1.5f);
    }

    // Toggle: casilla de papel; activo = marca de tajo en X carmesi
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool) override
    {
        using namespace juce;
        auto r = b.getLocalBounds().toFloat();
        Rectangle<float> box (r.getX() + 2.0f, r.getCentreY() - 11.0f, 22.0f, 22.0f);

        g.setColour (Kx::paper);
        g.fillRect (box);
        g.setColour (Kx::gold);
        g.drawRect (box, 2.0f);

        if (b.getToggleState())
        {
            Path x;
            x.startNewSubPath (box.getX() + 4.0f, box.getY() + 4.0f);
            x.lineTo (box.getRight() - 4.0f, box.getBottom() - 4.0f);
            x.startNewSubPath (box.getRight() - 4.0f, box.getY() + 4.0f);
            x.lineTo (box.getX() + 4.0f, box.getBottom() - 4.0f);
            g.setColour (Kx::crimson);
            g.strokePath (x, PathStrokeType (3.0f));
        }

        g.setColour (Kx::paper);
        g.setFont (Kx::font (13.0f));
        g.drawText (b.getButtonText(), r.withTrimmedLeft (32.0f).toNearestInt(), Justification::centredLeft);
    }
};

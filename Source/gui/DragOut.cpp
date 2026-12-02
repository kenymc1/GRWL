#include "DragOut.h"
#include "PluginProcessor.h"

namespace toxn::ui
{
DragOut::DragOut (ToxnAudioProcessor& p) : proc (p)
{
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}

void DragOut::update()
{
    auto& t = proc.getTakes();
    const bool rec = t.isRecording();
    const long long s = t.changeStamp();
    const auto now = juce::Time::getMillisecondCounter();
    // a take in progress changes every block: redraw it a few times a second, a finished one once
    if (s != stamp && (! rec || ! recording || now - lastCopy > 200))
    {
        stamp = s; recording = rec; lastCopy = now;
        auto take = t.copyTake();
        const int n = take.audio.getNumSamples();
        hasTake = n > 16 && take.sampleRate > 0.0;
        peaks.clear();
        if (hasTake)
        {
            const int cols = 64;
            peaks.resize (cols);
            for (int c = 0; c < cols; ++c)
            {
                const int a = (int) ((juce::int64) n * c / cols), b = std::max (a + 1, (int) ((juce::int64) n * (c + 1) / cols));
                float mx = 0.0f;
                for (int ch = 0; ch < 2; ++ch)
                {
                    const float* d = take.audio.getReadPointer (ch);
                    for (int i = a; i < b && i < n; ++i) mx = std::max (mx, std::abs (d[i]));
                }
                peaks[(size_t) c] = { -mx, mx };
            }
            seconds = (float) (n / take.sampleRate);
            note = noteName (take.note);
        }
        repaint();
    }
    else if (rec != recording) { recording = rec; repaint(); }
    if (errorUntil != 0 && now > errorUntil) { errorUntil = 0; error = {}; repaint(); }
}

juce::String DragOut::getTooltip()
{
    if (error.isNotEmpty()) return error;
    return "DRAG: drag this into Live (or any DAW) to drop what you just played as a WAV. It keeps your last phrase, "
           "from the first note until it rings out, up to 30 seconds. Right-click to save it somewhere or open the folder.";
}

juce::File DragOut::fileForDrag (juce::String& err)
{
    const auto name = proc.getPresetName();
    auto& t = proc.getTakes();
    // reuse the file for a finished take that's already been written, unless the sound was renamed
    if (! t.isRecording() && t.changeStamp() == writtenStamp && name == writtenName && written.existsAsFile()) return written;
    auto f = proc.writeTake (err);
    if (f.existsAsFile())
    {
        written = f; writtenName = name;
        writtenStamp = t.isRecording() ? -2 : t.changeStamp();
    }
    return f;
}

void DragOut::mouseDown (const juce::MouseEvent& e)
{
    dragging = false;
    if (e.mods.isPopupMenu()) showMenu();
}

void DragOut::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.mods.isPopupMenu() || e.getDistanceFromDragStart() < 4) return;
    dragging = true;
    juce::String err;
    const auto f = fileForDrag (err);
    if (! f.existsAsFile())
    {
        error = err.isNotEmpty() ? err : juce::String ("Play a note first, then drag.");
        errorUntil = juce::Time::getMillisecondCounter() + 3000;
        repaint();
        return;
    }
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
}

void DragOut::mouseUp (const juce::MouseEvent& e)
{
    if (! dragging && ! e.mods.isPopupMenu() && e.mouseWasClicked() && ! hasTake)
    {
        error = "Play a note first, then drag.";
        errorUntil = juce::Time::getMillisecondCounter() + 3000;
        repaint();
    }
    dragging = false;
}

void DragOut::showMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Save as WAV...", hasTake);
    m.addItem (2, "Show the bounce folder");
    juce::Component::SafePointer<DragOut> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r)
    {
        if (safe == nullptr || r == 0) return;
        if (r == 2)
        {
            auto folder = ToxnAudioProcessor::bounceFolder();
            folder.createDirectory();
            if (safe->written.existsAsFile()) safe->written.revealToUser(); else folder.revealToUser();
            return;
        }
        juce::String err;
        const auto src = safe->fileForDrag (err);
        if (! src.existsAsFile()) { safe->error = err; safe->errorUntil = juce::Time::getMillisecondCounter() + 3000; safe->repaint(); return; }
        safe->chooser = std::make_unique<juce::FileChooser> ("Save the sound as", juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                                                                 .getChildFile (src.getFileName()), "*.wav");
        safe->chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                                    [src] (const juce::FileChooser& fc)
                                    {
                                        auto dest = fc.getResult();
                                        if (dest == juce::File()) return;
                                        if (! dest.hasFileExtension ("wav")) dest = dest.withFileExtension ("wav");
                                        src.copyFileTo (dest);
                                    });
    });
}

void DragOut::paint (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    const auto r = getLocalBounds().toFloat();
    const bool live = hasTake && error.isEmpty();
    drawPanel (g, r, hover && live ? col::panel2 : juce::Colour (26, 26, 30), live ? (hover ? t.acc : t.dim (0.5f)) : col::edge, 6.0f);

    // a grip, so it reads as something to pick up
    g.setColour (live ? t.acc : col::faint);
    for (int row = 0; row < 3; ++row)
        for (int c = 0; c < 2; ++c)
            g.fillEllipse (9.0f + 4.0f * (float) c, r.getCentreY() - 5.0f + 4.0f * (float) row, 2.0f, 2.0f);

    if (error.isNotEmpty())
    {
        g.setColour (juce::Colour (255, 120, 110));
        g.setFont (LnF::inter (W::bold, 8.0f));
        g.drawFittedText (error, getLocalBounds().withTrimmedLeft (22).withTrimmedRight (6), juce::Justification::centredLeft, 1, 0.7f);
        return;
    }
    if (! hasTake)
    {
        text (g, 22.0f, r.getCentreY() - 6.0f, "PLAY, THEN DRAG", col::muted, 8.0f, W::bold, -1, 0.8f);
        return;
    }
    // a tiny picture of the take
    const juce::Rectangle<float> w (22.0f, 4.0f, r.getWidth() - 86.0f, r.getHeight() - 8.0f);
    const float dx = w.getWidth() / (float) peaks.size(), half = w.getHeight() * 0.5f;
    float top = 0.0f;
    for (auto& pk : peaks) top = std::max (top, pk.second);
    const float k = top > 0.0f ? 1.0f / top : 1.0f;
    g.setColour (recording ? t.hi : t.acc.withAlpha (0.85f));
    for (size_t i = 0; i < peaks.size(); ++i)
    {
        const float h = std::max (1.0f, peaks[i].second * k * half);
        g.fillRect (w.getX() + dx * (float) i, w.getCentreY() - h, std::max (1.0f, dx - 0.6f), h * 2.0f);
    }
    text (g, r.getRight() - 8.0f, 3.0f, "DRAG", live ? t.acc : col::muted, 8.5f, W::extraBold, 1, 1.2f);
    text (g, r.getRight() - 8.0f, 13.0f, (recording ? juce::String ("REC ") : note + " ") + juce::String (seconds, 1) + " s", col::muted, 6.5f, W::bold, 1, 0.4f);
}
} // namespace toxn::ui

// Checks the About splash in the plugin's own window: the logo opens it, Esc and a click close it.
// Run under a display (xvfb-run on Linux). With ABOUT_SHOTS=/some/dir set it also saves pictures there.
// Built with ABOUT_PROCESSOR set to the plugin's processor class.
#include "PluginProcessor.h"
#include "gui/AboutSplash.h"
#include <cstdio>

static int failures = 0, checks = 0;
#define CHECK(cond, msg) do { ++checks; const bool ok_ = (cond); if (! ok_) ++failures; std::printf ("  %s: %s\n", ok_ ? "ok" : "FAIL", msg); } while (0)

#if JUCE_LINUX
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); }
static void waitMs (int ms)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
    while (juce::Time::getMillisecondCounter() < end)
        if (! juce::detail::dispatchNextMessageOnSystemQueue (true))
            juce::Thread::sleep (2);
}
#else
static void waitMs (int ms) { juce::Thread::sleep (ms); }
#endif

template <typename T> static T* findChild (juce::Component& c)
{
    if (auto* t = dynamic_cast<T*> (&c)) return t;
    for (auto* k : c.getChildren()) if (auto* t = findChild<T> (*k)) return t;
    return nullptr;
}

static void shot (juce::Component& c, const char* name)
{
    const auto dir = juce::SystemStats::getEnvironmentVariable ("ABOUT_SHOTS", {});
    if (dir.isEmpty()) return;
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
    auto f = juce::File (dir).getChildFile (name);
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (img, os);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    {
        ABOUT_PROCESSOR p;
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto* logo = findChild<mcea::LogoHotspot> (*ed);
        auto* about = findChild<mcea::AboutSplash> (*ed);
        std::printf ("ABOUT\n");
        CHECK (logo != nullptr && about != nullptr && ! about->isVisible(), "the window has a logo button and a hidden About splash");
        if (logo != nullptr && about != nullptr)
        {
            CHECK (logo->getY() < 90 && logo->getX() < 100, "the button sits over the plugin's logo at the top left");
            waitMs (300);
            shot (*ed, "main.png");
            logo->onClick();
            waitMs (600);
            CHECK (about->isVisible() && about->getAlpha() > 0.99f, "clicking the logo opens About");
            shot (*ed, "about.png");
            about->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
            CHECK (! about->isVisible(), "Esc closes it");
            logo->onClick();
            waitMs (300);
            about->mouseUp (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), {}, {}, 1.0f, 0, 0, 0, 0,
                                              about, about, juce::Time::getCurrentTime(), {}, juce::Time::getCurrentTime(), 1, false));
            CHECK (! about->isVisible(), "a click anywhere closes it too");
        }
        ed.reset();
        p.releaseResources();
    }
    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}

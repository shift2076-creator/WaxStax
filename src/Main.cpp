#include <juce_gui_basics/juce_gui_basics.h>
#include "MainComponent.h"

class MainWindow final : public juce::DocumentWindow
{
public:
    explicit MainWindow (const juce::String& name)
        : DocumentWindow (name, juce::Colour (0xff1d2027), DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new MainComponent(), true);
        setResizable (true, false);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }

    MainComponent& content() { return *static_cast<MainComponent*> (getContentComponent()); }

    void closeButtonPressed() override
    {
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }
};

class WaxStaxApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }

    void initialise (const juce::String&) override { window = std::make_unique<MainWindow> (getApplicationName()); }
    void shutdown() override                       { window.reset(); }

    void systemRequestedQuit() override
    {
        if (window != nullptr)
            window->content().confirmDiscard ([] { JUCEApplication::quit(); });
        else
            quit();
    }

private:
    std::unique_ptr<MainWindow> window;
};

START_JUCE_APPLICATION (WaxStaxApplication)

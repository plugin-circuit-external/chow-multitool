/*
    The preset menu in a web page. The original's opens the presets' folder and lets the user choose another one, which pages can't.
    Here the presets are in the original's folder, which the module keeps, a preset from a file is copied into it, and the current
    one can be saved to a file. Names are free: what a file name can't have is left out of the file's name only.
*/

#include "gui/Toolbar/PresetsComponent.h"

#include "gui/Shared/ErrorMessageView.h"
#include "gui/Waveshaper/WaveshaperPlot.h"

namespace gui::presets
{
using chowdsp::presets::Preset;

namespace
{
/** The original takes any JSON with a preset's tags. What is in a number's place then throws. */
bool canLoad (const Preset& preset)
{
    if (! preset.isValid())
        return false;

    try
    {
        const auto& state = preset.getState();
        for (const auto& value : state.at ("preset_params"))
            if (! value.is_number() && ! value.is_boolean())
                return false;

        if (! state.at ("preset_params").is_object())
            return false;

        if (state.contains ("ws_state"))
        {
            const auto& list = state.at ("ws_state");
            if (! list.is_array() || list.size() % 2 != 0)
                return false;

            dsp::waveshaper::ExtraState curves;
            for (size_t i = 0; i < list.size(); i += 2)
            {
                if (! list[i + 1].is_array())
                    return false;
                pfr::for_each_field (curves, [&] (auto& curve)
                                     {
                                         if (list[i].get<std::string>() == curve.name)
                                             curve.deserialize (list[i + 1]); });
            }
        }
        return true;
    }
    catch (const std::exception&)
    {
        return false;
    }
}

juce::String getFileName (const juce::String& presetName, const juce::String& extension)
{
    // "~" at the start would be the home folder, "." a hidden file
    const auto name = juce::File::createLegalFileName (presetName).trimCharactersAtStart ("~. ").trimEnd();
    return (name.isEmpty() ? juce::String ("Preset") : name) + extension;
}
} // namespace

void PresetsComponent::mouseDown (const juce::MouseEvent&)
{
    juce::PopupMenu menu;
    menuInterface->addPresetsToMenu (menu);

    using Item = chowdsp::presets::frontend::MenuInterface::ExtraMenuItems;
    menuInterface->addExtraMenuItems (menu,
                                      { Item::Separator,
                                        Item::Reset,
                                        Item::Save_Preset_As,
                                        Item::Resave_Preset,
                                        Item::Delete_Preset,
                                        Item::Separator,
                                        Item::Copy_Current_Preset,
                                        Item::Paste_Preset });

    const auto add = [this, &menu] (const char* text, auto function)
    {
        menu.addItem (text, [safe = juce::Component::SafePointer (this), function]
                      {
                          if (safe != nullptr)
                              (safe.getComponent()->*function)(); });
    };
    add ("Load Preset From File", &PresetsComponent::importPreset);
    add ("Save Current Preset To File", &PresetsComponent::exportPreset);

    menu.setLookAndFeel (&getLookAndFeel());
    menu.showMenuAsync (juce::PopupMenu::Options {}
                            .withTargetComponent (this)
                            .withStandardItemHeight (proportionOfHeight (0.75f)));
}

void PresetsComponent::saveUserPreset (nlohmann::json&& presetState)
{
    chowdsp::presets::PresetsComponent::saveUserPreset (nlohmann::json (presetState)); // shows the text editor

    presetNameEditor.onReturnKey = [this, presetState = std::move (presetState)]() mutable
    {
        const auto name = presetNameEditor.getText().trim();
        auto preset = presetManager.getUserPresetForState (name.isEmpty() ? juce::String ("Preset") : name, std::move (presetState));
        hidePresetNameEditor();
        store (std::move (preset));
    };
}

void PresetsComponent::store (Preset&& preset)
{
    const auto file = presetManager.getUserPresetPath().getChildFile (getFileName (preset.getName(), presetManager.getPresetFileExtension()));
    if (! file.existsAsFile())
        presetManager.saveUserPreset (file, std::move (preset));
    else
        confirmAndOverwritePresetFile (file, std::move (preset), [this] (const juce::File& presetFile, Preset&& p)
                                       { presetManager.saveUserPreset (presetFile, std::move (p)); });
}

void PresetsComponent::importPreset()
{
    const auto extension = presetManager.getPresetFileExtension();
    fileChooser = std::make_unique<juce::FileChooser> ("Load Preset", juce::File(), "*" + extension);
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this, extension] (const juce::FileChooser& chooser)
                              {
                                  if (chooser.getResults().isEmpty())
                                      return;

                                  Preset preset { chooser.getResult() };
                                  if (! canLoad (preset))
                                  {
                                      showFailedToLoadPresetMessage (preset);
                                      return;
                                  }

                                  const auto file = presetManager.getUserPresetPath().getChildFile (getFileName (preset.getName(), extension));
                                  if (const Preset existing { file }; existing == preset)
                                      presetManager.loadPreset (existing);
                                  else
                                      store (std::move (preset)); });
}

void PresetsComponent::exportPreset()
{
    const auto* current = presetManager.getCurrentPreset();
    if (current == nullptr)
        return;

    // What is heard, not what the preset was before it was changed
    const auto preset = std::make_shared<Preset> (current->getName(), current->getVendor(), presetManager.getSaveLoadHelper().savePresetState(), current->getCategory());
    const auto extension = presetManager.getPresetFileExtension();
    fileChooser = std::make_unique<juce::FileChooser> ("Save Preset", juce::File ("/" + getFileName (preset->getName(), extension)), "*" + extension);
    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode, [preset] (const juce::FileChooser& chooser)
                              {
                                  if (chooser.getResult() != juce::File())
                                      chowdsp::JSONUtils::toFile (preset->toJson(), chooser.getResult(), 4); });
}

void PresetsComponent::showFailedToLoadPresetMessage (const Preset& preset)
{
    ErrorMessageView::showErrorMessage ("Failed To Load Preset!",
                                        preset.getName().isEmpty() ? juce::String ("Failed to load preset!") : "Failed to load preset: " + preset.getName(),
                                        "OK",
                                        this);
}
} // namespace gui::presets

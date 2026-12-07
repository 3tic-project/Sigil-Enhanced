
#include "ModifiedVerPrefsWidget.h"
#include "Misc/SettingsStore.h"
#include "Misc/SettingsStoreExtend.h"

ModifiedVerPrefsWidget::ModifiedVerPrefsWidget()
{
    ui.setupUi(this);
    ui.cbDoubleClickSelection->setItemData(0, QStringLiteral("element-content"));
    ui.cbDoubleClickSelection->setItemData(1, QStringLiteral("word"));
    ui.cbDoubleClickSelection->setItemData(2, QStringLiteral("sentence"));
    readSettings();
    connectSignalsToSlots();
}

PreferencesWidget::ResultActions ModifiedVerPrefsWidget::saveSettings()
{
    PreferencesWidget::ResultActions results = PreferencesWidget::ResultAction_None;

    SettingsStoreExtend sse;
    SettingsStore settings;

    settings.setCodeViewDoubleClickSelection(
        ui.cbDoubleClickSelection->currentData().toString());

    // XHTML Fomat Configure
    sse.setXhtmlFormat(ui.editXHTMLFormat->toPlainText());

    // modified: CodeCompleterParser
    bool needToReset = false;
    bool completer_enabled = ui.EnableCompleter->isChecked();
    bool emmet_enabled = ui.EnableEmmet->isChecked();
    bool old_completerEnabled = sse.getCompleterEnabled();
    bool old_emmetEnabled = sse.getEmmetEnabled();
    needToReset = completer_enabled != old_completerEnabled || emmet_enabled != old_emmetEnabled;
    if (needToReset) {
        sse.setCompleterEnabled(completer_enabled);
        sse.setEmmetEnabled(emmet_enabled);
        results = results | PreferencesWidget::ResultAction_ReloadTabs;
    }
    // modified: TxtImporting
    bool ignore_blankline = ui.IgnoreBlankLine->isChecked();
    if (ignore_blankline != sse.getIgnoreBlankLine())
        sse.setIgnoreBlankLine(ignore_blankline);
    sse.setExportPlainTextImageAlt(ui.ExportImageAlt->isChecked());

    // modified: FindReplacePlus
    bool isFindReplaceEnhancedMode = ui.rbEnhancedMode->isChecked();
    if (isFindReplaceEnhancedMode != sse.getFindReplaceEnhancedMode())
        results = results | PreferencesWidget::ResultAction_RefreshFindRepWidget;
        sse.setFindReplaceEnhancedMode(isFindReplaceEnhancedMode);
    sse.setReplaceAllCheckpoint(ui.cbReplaceAllCheckpoint->isChecked());

    QString other_group_target = QStringLiteral("inactive");
    if (ui.rbOtherGroupLower->isChecked()) {
        other_group_target = QStringLiteral("lower");
    } else if (ui.rbOtherGroupUpper->isChecked()) {
        other_group_target = QStringLiteral("upper");
    }
    sse.setOtherGroupTarget(other_group_target);

    sse.setDivParagraphConvertBlankLines(ui.cbDivParagraphBlankLines->isChecked());
    sse.setDivParagraphConvertSceneBreaks(ui.cbDivParagraphSceneBreaks->isChecked());
    sse.setDivParagraphConvertImageWrappers(ui.cbDivParagraphImageWrappers->isChecked());
    sse.setDivParagraphConvertSingleBlockWrappers(
        ui.cbDivParagraphSingleBlockWrappers->isChecked());
    sse.setDivParagraphFormatSource(ui.cbDivParagraphFormatSource->isChecked());

    return results;
}

void ModifiedVerPrefsWidget::readSettings()
{
    SettingsStoreExtend sse;
    SettingsStore settings;

    const int double_click_index = ui.cbDoubleClickSelection->findData(
        settings.codeViewDoubleClickSelection());
    ui.cbDoubleClickSelection->setCurrentIndex(double_click_index >= 0 ? double_click_index : 0);

    // XHTML Fomat Configure
    if (sse.getXhtmlFormat().isNull()) {
        ui.editXHTMLFormat->setDefaultText();
    }
    else {
        ui.editXHTMLFormat->setPlainText(sse.getXhtmlFormat());
    }

    // modified: CodeCompleterParser
    bool completerEnabled = sse.getCompleterEnabled();
    bool emmetEnabled = sse.getEmmetEnabled();
    ui.EnableCompleter->setChecked(completerEnabled);
    ui.EnableEmmet->setChecked(emmetEnabled);
    // modified: TxtImporting
    ui.IgnoreBlankLine->setChecked(sse.getIgnoreBlankLine());
    ui.ExportImageAlt->setChecked(sse.exportPlainTextImageAlt());
    // modified: FindReplacePlus
    bool isFindReplaceEnhancedMode = sse.getFindReplaceEnhancedMode();
    if (isFindReplaceEnhancedMode) {
        ui.rbEnhancedMode->setChecked(true);
    }
    else {
        ui.rbOriginalMode->setChecked(true);
    }

    ui.cbReplaceAllCheckpoint->setChecked(sse.replaceAllCheckpoint());
    const QString other_group_target = sse.getOtherGroupTarget();
    if (other_group_target == QLatin1String("lower")) {
        ui.rbOtherGroupLower->setChecked(true);
    } else if (other_group_target == QLatin1String("upper")) {
        ui.rbOtherGroupUpper->setChecked(true);
    } else {
        ui.rbOtherGroupInactive->setChecked(true);
    }

    ui.cbDivParagraphBlankLines->setChecked(sse.getDivParagraphConvertBlankLines());
    ui.cbDivParagraphSceneBreaks->setChecked(sse.getDivParagraphConvertSceneBreaks());
    ui.cbDivParagraphImageWrappers->setChecked(sse.getDivParagraphConvertImageWrappers());
    ui.cbDivParagraphSingleBlockWrappers->setChecked(
        sse.getDivParagraphConvertSingleBlockWrappers());
    ui.cbDivParagraphFormatSource->setChecked(sse.getDivParagraphFormatSource());

}

void ModifiedVerPrefsWidget::connectSignalsToSlots()
{
    connect(ui.htmlFormatResetButton, SIGNAL(clicked()), this, SLOT(resetXhtmlFormat())); // XHTML Fomat Configure
}

void ModifiedVerPrefsWidget::resetXhtmlFormat()
{
    ui.editXHTMLFormat->setDefaultText();
}

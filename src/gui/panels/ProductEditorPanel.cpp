#include "ProductEditorPanel.hpp"
#include "FitArchive.hpp"
#include "../utils/SettingsManager.hpp"
#include "../utils/FileDialogHelper.hpp"
#include "../utils/GuiUtils.hpp"
#include "../utils/DataDirectoryResolver.hpp"
#include "../utils/MetadataCache.hpp"
#include "../../parsers/binary-mapper.hpp"
#include "../../parsers/product-scanner.hpp"
#include "../../parsers/sport-scanner.hpp"
#include "../../parsers/sport-replacer.hpp"
#include "../../metadata/sports.hpp"
#include "shorten/ShortenEditorPanel.hpp"
#include "track/TrackReplaceEditorPanel.hpp"
#include <fit.hpp>
#include <fit_profile.hpp>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/statline.h>
#include <wx/msgdlg.h>
#include <wx/filedlg.h>
#include <wx/scrolwin.h>
#include <wx/choice.h>
#include <wx/odcombo.h>
#include <wx/checkbox.h>
#include <sstream>
#include <iostream>

enum {
    ID_APPLY = 2000,
    ID_ADD_FAVORITE,
    ID_FAVORITES_LIST,
    ID_SPORT_CHOICE,
    ID_APPLY_SPORT,
    ID_SHOW_SPORT_CODES
};

wxBEGIN_EVENT_TABLE(ProductEditorPanel, wxPanel)
    EVT_BUTTON(ID_APPLY, ProductEditorPanel::OnApply)
    EVT_BUTTON(ID_ADD_FAVORITE, ProductEditorPanel::OnAddFavorite)
    EVT_LIST_ITEM_SELECTED(ID_FAVORITES_LIST, ProductEditorPanel::OnFavoriteSelected)
    EVT_COMBOBOX(ID_SPORT_CHOICE, ProductEditorPanel::OnSportSelected)
    EVT_BUTTON(ID_APPLY_SPORT, ProductEditorPanel::OnApplySport)
    EVT_CHECKBOX(ID_SHOW_SPORT_CODES, ProductEditorPanel::OnShowSportCodesToggle)
wxEND_EVENT_TABLE()

ProductEditorPanel::ProductEditorPanel(wxWindow* parent)
    : wxPanel(parent, wxID_ANY),
      m_mainSizer(nullptr),
      m_activityTitleText(nullptr),
      m_activityHeaderText(nullptr),
      m_titleLabel(nullptr),
      m_filePathLabel(nullptr),
      m_filePathValue(nullptr),
      m_currentProductLabel(nullptr),
      m_currentProductValue(nullptr),
      m_newProductLabel(nullptr),
      m_newProductInput(nullptr),
      m_applyButton(nullptr),
      m_favoriteNameLabel(nullptr),
      m_favoriteNameInput(nullptr),
      m_addFavoriteButton(nullptr),
      m_favoritesList(nullptr),
      m_showSportCodesCheckBox(nullptr),
      m_currentSportLabel(nullptr),
      m_currentSportValue(nullptr),
      m_currentSubsportLabel(nullptr),
      m_currentSubsportValue(nullptr),
      m_newSportLabel(nullptr),
      m_newSportChoice(nullptr),
      m_newSubsportLabel(nullptr),
      m_newSubsportChoice(nullptr),
      m_applySportButton(nullptr),
      m_shortenPanel(nullptr),
      m_trackPanel(nullptr),
      m_currentProductId(-1),
      m_currentSportId(FIT_SPORT_INVALID),
      m_currentSubsportId(FIT_SUB_SPORT_INVALID),
      m_hasSelection(false),
      m_iconFontLoaded(false),
      m_showSportCodes(false) {

    LoadIconFont();
    CreateLayout();
    LoadFavoriteProducts();
    ClearSelection();
}

void ProductEditorPanel::CreateLayout() {
    // Create main panel sizer
    m_mainSizer = new wxBoxSizer(wxVERTICAL);

    // Header section (activity title, icon/date/file line, separator) - wrapped in its
    // own sizer with an outer border so the inset matches ActivityDetailsPanel's header,
    // which nests the same items inside a bordered contentSizer.
    wxBoxSizer* headerSizer = new wxBoxSizer(wxVERTICAL);

    // Activity title (name, bigger bold font)
    m_activityTitleText = new wxStaticText(this, wxID_ANY, "No workout selected");
    wxFont activityNameFont = m_activityTitleText->GetFont();
    activityNameFont.SetPointSize(activityNameFont.GetPointSize() + 4);
    activityNameFont.SetWeight(wxFONTWEIGHT_BOLD);
    m_activityTitleText->SetFont(activityNameFont);
    headerSizer->Add(m_activityTitleText, 0, wxALL, 10);

    // Icon + sport name | date | file name (larger icon font for icon, normal for text)
    // Height is left to DoGetBestSize() so the box is tall enough for the 24pt icon glyph.
    m_activityHeaderText = new SportStaticText(this, wxID_ANY, m_headerIconFont);
    headerSizer->Add(m_activityHeaderText, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);

    // Separator line
    headerSizer->Add(new wxStaticLine(this), 0, wxEXPAND | wxLEFT | wxRIGHT, 10);

    m_mainSizer->Add(headerSizer, 0, wxEXPAND | wxALL, 10);

    // Title
    m_titleLabel = new wxStaticText(this, wxID_ANY, "Product Editor");
    wxFont titleFont = m_titleLabel->GetFont();
    titleFont.SetPointSize(titleFont.GetPointSize() + 2);
    titleFont.SetWeight(wxFONTWEIGHT_BOLD);
    m_titleLabel->SetFont(titleFont);
    m_mainSizer->Add(m_titleLabel, 0, wxALL | wxALIGN_CENTER_HORIZONTAL, 10);

    // Create scrolled window as container
    wxScrolledWindow* scrollWin = new wxScrolledWindow(this, wxID_ANY);
    scrollWin->SetScrollRate(10, 10);

    // Create static box sizer for "Product ID Editor" section
    wxStaticBoxSizer* productBox = new wxStaticBoxSizer(wxVERTICAL, scrollWin, "\u00A0\u00A0Product ID Editor\u00A0\u00A0");

    // Make the static box label bold and larger
    wxStaticBox* staticBox = productBox->GetStaticBox();
    wxFont boxFont = staticBox->GetFont();
    boxFont.SetPointSize(boxFont.GetPointSize() + 1);
    boxFont.SetWeight(wxFONTWEIGHT_BOLD);
    staticBox->SetFont(boxFont);

    // Main horizontal sizer for left and right panels
    wxBoxSizer* horizontalSizer = new wxBoxSizer(wxHORIZONTAL);

    // Left panel - File info and editing
    wxBoxSizer* leftSizer = new wxBoxSizer(wxVERTICAL);
    leftSizer->Add(new wxStaticText(scrollWin, wxID_ANY, "File Information"), 0, wxALL | wxALIGN_LEFT, 5);

    // File info grid
    wxFlexGridSizer* infoGrid = new wxFlexGridSizer(2, 2, 5, 15);
    infoGrid->AddGrowableCol(1);

    m_filePathLabel = new wxStaticText(scrollWin, wxID_ANY, "File:");
    m_currentProductLabel = new wxStaticText(scrollWin, wxID_ANY, "Current Product ID:");

    wxFont labelFont = m_filePathLabel->GetFont();
    labelFont.SetWeight(wxFONTWEIGHT_BOLD);
    m_filePathLabel->SetFont(labelFont);
    m_currentProductLabel->SetFont(labelFont);

    m_filePathValue = new wxStaticText(scrollWin, wxID_ANY, "No file selected");
    m_currentProductValue = new wxStaticText(scrollWin, wxID_ANY, "-");

    infoGrid->Add(m_filePathLabel, 0, wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL);
    infoGrid->Add(m_filePathValue, 0, wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL | wxEXPAND);
    infoGrid->Add(m_currentProductLabel, 0, wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL);
    infoGrid->Add(m_currentProductValue, 0, wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL | wxEXPAND);

    leftSizer->Add(infoGrid, 0, wxALL | wxEXPAND, 10);

    // Editing controls
    leftSizer->Add(new wxStaticText(scrollWin, wxID_ANY, "Replace Product ID"), 0, wxALL | wxALIGN_LEFT, 5);

    wxBoxSizer* editSizer = new wxBoxSizer(wxHORIZONTAL);
    m_newProductLabel = new wxStaticText(scrollWin, wxID_ANY, "New Product ID:");
    m_newProductInput = new wxSpinCtrl(scrollWin, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                                       wxSP_ARROW_KEYS, 0, FIT_UINT16_INVALID, 0);
    m_applyButton = new wxButton(scrollWin, ID_APPLY, "Apply");

    editSizer->Add(m_newProductLabel, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
    editSizer->Add(m_newProductInput, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
    editSizer->Add(m_applyButton, 0, wxALIGN_CENTER_VERTICAL);

    leftSizer->Add(editSizer, 0, wxALL | wxEXPAND, 10);

    // Favorite products management
    leftSizer->Add(new wxStaticText(scrollWin, wxID_ANY, "Add to Favorites"), 0, wxALL | wxALIGN_LEFT, 5);

    wxBoxSizer* favSizer = new wxBoxSizer(wxHORIZONTAL);
    m_favoriteNameLabel = new wxStaticText(scrollWin, wxID_ANY, "Name:");
    m_favoriteNameInput = new wxTextCtrl(scrollWin, wxID_ANY, "", wxDefaultPosition, FromDIP(wxSize(150, -1)));
    m_addFavoriteButton = new wxButton(scrollWin, ID_ADD_FAVORITE, "Add");

    favSizer->Add(m_favoriteNameLabel, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
    favSizer->Add(m_favoriteNameInput, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
    favSizer->Add(m_addFavoriteButton, 0, wxALIGN_CENTER_VERTICAL);

    leftSizer->Add(favSizer, 0, wxALL | wxEXPAND, 10);

    horizontalSizer->Add(leftSizer, 1, wxALL | wxEXPAND, 10);

    // Right panel - Favorites list
    wxBoxSizer* rightSizer = new wxBoxSizer(wxVERTICAL);
    rightSizer->Add(new wxStaticText(scrollWin, wxID_ANY, "Favorite Products"), 0, wxALL | wxALIGN_LEFT, 5);

    m_favoritesList = new wxListCtrl(scrollWin, ID_FAVORITES_LIST, wxDefaultPosition, FromDIP(wxSize(250, 200)),
                                     wxLC_REPORT | wxLC_SINGLE_SEL);
    m_favoritesList->AppendColumn("ID", wxLIST_FORMAT_LEFT, FromDIP(60));
    m_favoritesList->AppendColumn("Name", wxLIST_FORMAT_LEFT, FromDIP(180));

    rightSizer->Add(m_favoritesList, 1, wxALL | wxEXPAND, 10);

    horizontalSizer->Add(rightSizer, 0, wxALL | wxEXPAND, 10);

    // Add horizontal layout to the static box
    productBox->Add(horizontalSizer, 1, wxALL | wxEXPAND, 10);

    // Create a vertical sizer to hold both sections
    wxBoxSizer* scrollSizer = new wxBoxSizer(wxVERTICAL);

    // Add Product ID Editor section
    scrollSizer->Add(productBox, 0, wxALL | wxEXPAND, 10);

    // Create static box sizer for "Sports Editor" section
    wxStaticBoxSizer* sportsBox = new wxStaticBoxSizer(wxVERTICAL, scrollWin, "\u00A0\u00A0Sports Editor\u00A0\u00A0");

    // Make the static box label bold and larger
    wxStaticBox* sportsStaticBox = sportsBox->GetStaticBox();
    wxFont sportsBoxFont = sportsStaticBox->GetFont();
    sportsBoxFont.SetPointSize(sportsBoxFont.GetPointSize() + 1);
    sportsBoxFont.SetWeight(wxFONTWEIGHT_BOLD);
    sportsStaticBox->SetFont(sportsBoxFont);

    // Sports Editor Layout
    wxBoxSizer* sportsSizer = new wxBoxSizer(wxVERTICAL);

    // Add "Show Sport Codes" checkbox
    m_showSportCodesCheckBox = new wxCheckBox(scrollWin, ID_SHOW_SPORT_CODES, "Show Sport Codes");
    m_showSportCodesCheckBox->SetValue(false);
    sportsSizer->Add(m_showSportCodesCheckBox, 0, wxALL | wxALIGN_LEFT, 10);

    // Current sport/subsport info
    sportsSizer->Add(new wxStaticText(scrollWin, wxID_ANY, "Current Sport"), 0, wxALL | wxALIGN_LEFT, 5);

    wxFlexGridSizer* sportInfoGrid = new wxFlexGridSizer(2, 2, 5, 15);
    sportInfoGrid->AddGrowableCol(1);

    m_currentSportLabel = new wxStaticText(scrollWin, wxID_ANY, "Sport:");
    m_currentSubsportLabel = new wxStaticText(scrollWin, wxID_ANY, "Subsport:");

    wxFont sportLabelFont = m_currentSportLabel->GetFont();
    sportLabelFont.SetWeight(wxFONTWEIGHT_BOLD);
    m_currentSportLabel->SetFont(sportLabelFont);
    m_currentSubsportLabel->SetFont(sportLabelFont);

    m_currentSportValue = new SportStaticText(scrollWin, wxID_ANY, m_iconFont);
    m_currentSportValue->SetMinSize(FromDIP(wxSize(300, 24)));
    m_currentSportValue->SetLabel("-");

    m_currentSubsportValue = new SportStaticText(scrollWin, wxID_ANY, m_iconFont);
    m_currentSubsportValue->SetMinSize(FromDIP(wxSize(300, 24)));
    m_currentSubsportValue->SetLabel("-");

    sportInfoGrid->Add(m_currentSportLabel, 0, wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL);
    sportInfoGrid->Add(m_currentSportValue, 0, wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL | wxEXPAND);
    sportInfoGrid->Add(m_currentSubsportLabel, 0, wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL);
    sportInfoGrid->Add(m_currentSubsportValue, 0, wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL | wxEXPAND);

    sportsSizer->Add(sportInfoGrid, 0, wxALL | wxEXPAND, 10);

    // Sport/Subsport editing controls
    sportsSizer->Add(new wxStaticText(scrollWin, wxID_ANY, "Replace Sport"), 0, wxALL | wxALIGN_LEFT, 5);

    wxFlexGridSizer* sportEditGrid = new wxFlexGridSizer(3, 3, 5, 10);
    sportEditGrid->AddGrowableCol(1);

    m_newSportLabel = new wxStaticText(scrollWin, wxID_ANY, "New Sport:");
    m_newSportChoice = new SportComboBox(scrollWin, ID_SPORT_CHOICE, m_iconFont);
    m_newSportChoice->SetMinSize(FromDIP(wxSize(250, -1)));

    m_newSubsportLabel = new wxStaticText(scrollWin, wxID_ANY, "New Subsport:");
    m_newSubsportChoice = new SportComboBox(scrollWin, wxID_ANY, m_iconFont);
    m_newSubsportChoice->SetMinSize(FromDIP(wxSize(250, -1)));

    m_applySportButton = new wxButton(scrollWin, ID_APPLY_SPORT, "Apply");

    sportEditGrid->Add(m_newSportLabel, 0, wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL);
    sportEditGrid->Add(m_newSportChoice, 0, wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL | wxEXPAND);
    sportEditGrid->Add(0, 0); // Empty cell

    sportEditGrid->Add(m_newSubsportLabel, 0, wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL);
    sportEditGrid->Add(m_newSubsportChoice, 0, wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL | wxEXPAND);
    sportEditGrid->Add(m_applySportButton, 0, wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL);

    sportsSizer->Add(sportEditGrid, 0, wxALL | wxEXPAND, 10);

    sportsBox->Add(sportsSizer, 1, wxALL | wxEXPAND, 10);

    // Populate sport choices
    PopulateSportChoices();

    // Add Sports Editor section
    scrollSizer->Add(sportsBox, 0, wxALL | wxEXPAND, 10);

    // Create static box sizer for "Shorten Activity" section
    wxStaticBoxSizer* shortenBox = new wxStaticBoxSizer(wxVERTICAL, scrollWin, "\u00A0\u00A0Shorten Activity\u00A0\u00A0");

    wxStaticBox* shortenStaticBox = shortenBox->GetStaticBox();
    wxFont shortenBoxFont = shortenStaticBox->GetFont();
    shortenBoxFont.SetPointSize(shortenBoxFont.GetPointSize() + 1);
    shortenBoxFont.SetWeight(wxFONTWEIGHT_BOLD);
    shortenStaticBox->SetFont(shortenBoxFont);

    m_shortenPanel = new ShortenEditorPanel(scrollWin);
    shortenBox->Add(m_shortenPanel, 1, wxALL | wxEXPAND, 10);

    scrollSizer->Add(shortenBox, 0, wxALL | wxEXPAND, 10);

    // Create static box sizer for "Replace Track" section (garmin-edit replace gpx)
    wxStaticBoxSizer* trackBox = new wxStaticBoxSizer(wxVERTICAL, scrollWin, "\u00A0\u00A0Replace Track (GPX) / Move Track\u00A0\u00A0");

    wxStaticBox* trackStaticBox = trackBox->GetStaticBox();
    wxFont trackBoxFont = trackStaticBox->GetFont();
    trackBoxFont.SetPointSize(trackBoxFont.GetPointSize() + 1);
    trackBoxFont.SetWeight(wxFONTWEIGHT_BOLD);
    trackStaticBox->SetFont(trackBoxFont);

    m_trackPanel = new TrackReplaceEditorPanel(scrollWin);
    trackBox->Add(m_trackPanel, 1, wxALL | wxEXPAND, 10);

    scrollSizer->Add(trackBox, 0, wxALL | wxEXPAND, 10);

    // Set the sizer for the scrolled window
    scrollWin->SetSizer(scrollSizer);

    // Add scrolled window to the main panel sizer with margin to separate from tab edge
    m_mainSizer->Add(scrollWin, 1, wxEXPAND | wxALL, 10);

    SetSizer(m_mainSizer);
}

void ProductEditorPanel::LoadFile(const std::string& filePath) {
    try {
        m_currentFilePath = filePath;
        m_hasSelection = true;

        if (m_shortenPanel) {
            m_shortenPanel->SetFile(filePath);
        }

        if (m_trackPanel) {
            m_trackPanel->SetFile(filePath);
        }

        // Use BinaryMapper and ProductScanner to read current product ID
        darauble::BinaryMapper mapper(filePath.c_str());
        mapper.parse();

        if (mapper.isParsed()) {
            // Read product ID
            darauble::ProductScanner productScanner(mapper);
            productScanner.scan();

            // Get the first product ID found (from file_id message)
            const auto& productIds = productScanner.productIds();
            if (!productIds.empty()) {
                // Read the product ID from the first offset (need mutable copy for readU16)
                uint64_t offset = productIds[0].offset;
                uint16_t productId = mapper.readU16(offset, productIds[0].architecture);
                m_currentProductId = productId;
            } else {
                m_currentProductId = -1;
            }

            // Read sport/subsport
            darauble::SportScanner sportScanner(mapper);
            sportScanner.scan();

            // Get sport and subsport IDs from the first session
            const auto& sportFields = sportScanner.getSportFields();
            const auto& subsportFields = sportScanner.getSubSportFields();

            if (!sportFields.empty()) {
                uint64_t offset = sportFields[0].offset;
                m_currentSportId = mapper.read(offset);
            } else {
                m_currentSportId = FIT_SPORT_INVALID;
            }

            if (!subsportFields.empty()) {
                uint64_t offset = subsportFields[0].offset;
                m_currentSubsportId = mapper.read(offset);
            } else {
                m_currentSubsportId = FIT_SUB_SPORT_INVALID;
            }
        } else {
            m_currentProductId = -1;
            m_currentSportId = FIT_SPORT_INVALID;
            m_currentSubsportId = FIT_SUB_SPORT_INVALID;
        }

        UpdateCurrentProductDisplay();
        UpdateCurrentSportDisplay();
        UpdateActivityHeader();

        // Refresh sport/subsport dropdowns to pre-select current values
        PopulateSportChoices();

    } catch (const std::exception& e) {
        m_currentProductId = -1;
        m_currentSportId = FIT_SPORT_INVALID;
        m_currentSubsportId = FIT_SUB_SPORT_INVALID;
        m_hasSelection = false;
        wxMessageBox(wxString::Format("Error reading file: %s", e.what()),
                    "Error", wxOK | wxICON_ERROR, this);
        ClearSelection();
    }
}

void ProductEditorPanel::OnTabActivated(const std::string& activityFilePath) {
    if (activityFilePath.empty()) {
        ClearSelection();
    } else {
        LoadFile(activityFilePath);
    }
}

void ProductEditorPanel::OnTabDeactivated() {
    // Nothing to do on deactivation
}

void ProductEditorPanel::ClearSelection() {
    m_hasSelection = false;
    m_currentFilePath.clear();
    m_currentProductId = -1;
    m_currentSportId = FIT_SPORT_INVALID;
    m_currentSubsportId = FIT_SUB_SPORT_INVALID;

    if (m_shortenPanel) {
        m_shortenPanel->Clear();
    }

    if (m_trackPanel) {
        m_trackPanel->Clear();
    }

    UpdateCurrentProductDisplay();
    UpdateCurrentSportDisplay();
    UpdateActivityHeader();

    // Refresh sport/subsport dropdowns (will select first items)
    PopulateSportChoices();
}

void ProductEditorPanel::UpdateActivityHeader() {
    if (!m_hasSelection || m_currentFilePath.empty()) {
        m_activityTitleText->SetLabel("No workout selected");
        m_activityHeaderText->SetLabel("");
        Layout();
        return;
    }

    // Load .meta file to get custom activity name and cached metadata
    // x.meta for x.fit and for x.fit.7z
    wxString metaPath = MetadataCache::GetMetaFilePath(wxString::FromUTF8(m_currentFilePath));

    ActivityDisplayData displayData;
    bool hasMetadata = false;

    if (wxFileExists(metaPath)) {
        hasMetadata = MetadataCache::LoadFromCache(wxString(m_currentFilePath), displayData);
    }

    wxFileName fn(m_currentFilePath);
    wxString filename = fn.GetFullName();

    if (hasMetadata) {
        // Use cached metadata from .meta file for custom name
        m_activityTitleText->SetLabel(displayData.name.IsEmpty() ? "Unnamed Activity" : displayData.name);

        // Build header: sport icon + sport name | date | filename
        wxString sportDisplay = displayData.sportIcon.IsEmpty() ? displayData.sportName :
                                (displayData.sportIcon + " " + displayData.sportName);
        m_activityHeaderText->SetLabel(sportDisplay + "  |  " + displayData.date + "  |  " + filename);
    } else {
        // Fallback: Extract from filename if no .meta file
        m_activityTitleText->SetLabel(wxString::FromUTF8(darauble::core::FitStem(m_currentFilePath)));
        m_activityHeaderText->SetLabel(filename);
    }

    Layout();
}

void ProductEditorPanel::UpdateCurrentProductDisplay() {
    if (m_hasSelection && !m_currentFilePath.empty()) {
        // Extract just the filename from the full path
        size_t pos = m_currentFilePath.find_last_of("/\\");
        std::string filename = (pos != std::string::npos) ? 
            m_currentFilePath.substr(pos + 1) : m_currentFilePath;
        
        m_filePathValue->SetLabel(filename);
        
        if (m_currentProductId >= 0) {
            // Use utility function to format product display
            m_currentProductValue->SetLabel(GuiUtils::GetProductDisplayString(m_currentProductId));
            m_newProductInput->SetValue(m_currentProductId);
        } else {
            m_currentProductValue->SetLabel("Unable to read");
            m_newProductInput->SetValue(0);
        }
        
        m_applyButton->Enable(true);
        m_addFavoriteButton->Enable(true);
    } else {
        m_filePathValue->SetLabel("No file selected");
        m_currentProductValue->SetLabel("-");
        m_newProductInput->SetValue(0);
        m_applyButton->Enable(false);
        m_addFavoriteButton->Enable(false);
    }
    
    Layout();
}

void ProductEditorPanel::OnApply(wxCommandEvent& event) {
    if (!m_hasSelection || m_currentFilePath.empty()) {
        wxMessageBox("No file selected", "Error", wxOK | wxICON_ERROR, this);
        return;
    }
    
    int newProductId = m_newProductInput->GetValue();
    if (newProductId == m_currentProductId) {
        wxMessageBox("New product ID is the same as current product ID", "Info", wxOK | wxICON_INFORMATION, this);
        return;
    }
    
    // Ask for output file with folder memory
    wxFileName currentFile(m_currentFilePath);
    wxString savePath = FileDialogHelper::GetSaveFile(
        this,
        "Save modified file as",
        currentFile.GetFullName(),
        "FIT files (*.fit;*.fit.7z)|*.fit;*.fit.7z|All files (*.*)|*.*",
        FileDialogType::FIT_SAVE,
        DefaultDirType::FIT_FILE_DIR,
        m_currentFilePath  // Context for default directory
    );

    if (savePath.IsEmpty()) {
        return;  // User cancelled
    }

    std::string outputPath = savePath.ToStdString();
    
    try {
        // Use the same logic as ProductCommand::replace
        darauble::BinaryMapper mapper(m_currentFilePath.c_str());
        mapper.parse();
        
        if (mapper.isParsed()) {
            uint16_t oldProductId = static_cast<uint16_t>(m_currentProductId);
            uint16_t newProductIdU16 = static_cast<uint16_t>(newProductId);
            
            darauble::ProductScanner scanner(mapper, oldProductId);
            scanner.scan();
            
            // Modify all matching product IDs
            for (const auto& productId : scanner.productIds()) {
                uint64_t offset = productId.offset;
                mapper.write(offset, newProductIdU16, productId.architecture);
            }
            
            mapper.writeCRC();
            mapper.save(outputPath.c_str());
            
            wxMessageBox(wxString::Format("Product ID successfully changed from %d to %d\nSaved to: %s", 
                        oldProductId, newProductId, outputPath), 
                        "Success", wxOK | wxICON_INFORMATION, this);
            
        } else {
            wxMessageBox("Failed to parse FIT file", "Error", wxOK | wxICON_ERROR, this);
        }
        
    } catch (const std::exception& e) {
        wxMessageBox(wxString::Format("Error processing file: %s", e.what()), 
                    "Error", wxOK | wxICON_ERROR, this);
    }
}

void ProductEditorPanel::OnAddFavorite(wxCommandEvent& event) {
    if (!m_hasSelection) {
        wxMessageBox("No file selected", "Error", wxOK | wxICON_ERROR, this);
        return;
    }
    
    std::string name = m_favoriteNameInput->GetValue().ToStdString();
    if (name.empty()) {
        wxMessageBox("Please enter a name for the product", "Error", wxOK | wxICON_ERROR, this);
        return;
    }
    
    int productId = m_newProductInput->GetValue();
    
    // Check if product ID already exists
    for (const auto& fav : m_favoriteProducts) {
        if (fav.id == productId) {
            wxMessageBox("Product ID already exists in favorites", "Error", wxOK | wxICON_ERROR, this);
            return;
        }
    }
    
    // Add to favorites
    m_favoriteProducts.push_back({productId, name});
    SaveFavoriteProducts();
    
    // Add to list control
    long index = m_favoritesList->GetItemCount();
    m_favoritesList->InsertItem(index, wxString::Format("%d", productId));
    m_favoritesList->SetItem(index, 1, name);
    
    // Clear input
    m_favoriteNameInput->Clear();
    
    wxMessageBox("Product added to favorites", "Success", wxOK | wxICON_INFORMATION, this);
}

void ProductEditorPanel::OnFavoriteSelected(wxListEvent& event) {
    long selectedIndex = event.GetIndex();
    if (selectedIndex >= 0 && selectedIndex < static_cast<long>(m_favoriteProducts.size())) {
        const FavoriteProduct& product = m_favoriteProducts[selectedIndex];
        m_newProductInput->SetValue(product.id);
    }
}

void ProductEditorPanel::LoadFavoriteProducts() {
    m_favoriteProducts.clear();
    m_favoritesList->DeleteAllItems();
    
    auto& settings = SettingsManager::Instance();
    int count = settings.GetInt("FavoriteProducts/Count", 0);
    
    for (int i = 0; i < count; i++) {
        int id = settings.GetInt(wxString::Format("FavoriteProducts/Product%d/ID", i), -1);
        std::string name = settings.GetString(wxString::Format("FavoriteProducts/Product%d/Name", i), "").ToStdString();
        
        if (id >= 0 && !name.empty()) {
            m_favoriteProducts.push_back({id, name});
            
            long index = m_favoritesList->GetItemCount();
            m_favoritesList->InsertItem(index, wxString::Format("%d", id));
            m_favoritesList->SetItem(index, 1, name);
        }
    }
}

void ProductEditorPanel::SaveFavoriteProducts() {
    auto& settings = SettingsManager::Instance();
    settings.SetInt("FavoriteProducts/Count", static_cast<int>(m_favoriteProducts.size()));

    for (size_t i = 0; i < m_favoriteProducts.size(); i++) {
        settings.SetInt(wxString::Format("FavoriteProducts/Product%zu/ID", i), m_favoriteProducts[i].id);
        settings.SetString(wxString::Format("FavoriteProducts/Product%zu/Name", i), m_favoriteProducts[i].name);
    }
}

// ========================
// Sports Editor Methods
// ========================

void ProductEditorPanel::LoadIconFont() {
    try {
        wxString fontPath = DataDirectoryResolver::FindDataFile("connect-icons.ttf");
        if (!fontPath.IsEmpty() && wxFileExists(fontPath)) {
            // Load the TTF file as a private font
            if (wxFont::AddPrivateFont(fontPath)) {
                // Create font using the face name "connect-icons"
                m_iconFont = wxFont(wxFontInfo(12).FaceName("connect-icons"));
                // Larger variant for the activity header, matching ActivityDetailsPanel's icon size
                m_headerIconFont = wxFont(wxFontInfo(24).FaceName("connect-icons"));
                m_iconFontLoaded = m_iconFont.IsOk();

                if (!m_iconFontLoaded) {
                    std::cerr << "Warning: Font loaded but wxFont creation failed" << std::endl;
                }
            } else {
                std::cerr << "Warning: Failed to add private font from: "
                         << fontPath.ToStdString() << std::endl;
                m_iconFontLoaded = false;
            }
        } else {
            std::cerr << "Warning: Icon font file not found: connect-icons.ttf" << std::endl;
            m_iconFontLoaded = false;
        }
    } catch (const std::exception& e) {
        std::cerr << "Error loading icon font: " << e.what() << std::endl;
        m_iconFontLoaded = false;
    }
}

void ProductEditorPanel::PopulateSportChoices() {
    using namespace darauble::metadata;

    m_newSportChoice->Clear();

    // Update icon font in the combo box if loaded
    if (m_iconFontLoaded) {
        m_newSportChoice->SetIconFont(m_iconFont);
    }

    // Build a sorted list of sports by name
    std::vector<std::pair<uint8_t, std::string>> sportsList;
    for (const auto& [id, metadata] : Sports::sportMetadata) {
        std::string displayName = metadata.iconChar + " " + metadata.name;
        if (m_showSportCodes) {
            displayName += " (" + std::to_string((int)id) + ")";
        }
        sportsList.push_back({id, displayName});
    }

    // Sort by name (after icon character)
    std::sort(sportsList.begin(), sportsList.end(),
              [](const auto& a, const auto& b) { return a.second < b.second; });

    // Add to choice control
    for (const auto& [id, name] : sportsList) {
        m_newSportChoice->Append(name, (void*)(uintptr_t)id);
    }

    // Pre-select current sport if available
    if (m_currentSportId != FIT_SPORT_INVALID) {
        for (size_t i = 0; i < m_newSportChoice->GetCount(); i++) {
            uint8_t id = (uint8_t)(uintptr_t)m_newSportChoice->GetClientData(i);
            if (id == m_currentSportId) {
                m_newSportChoice->SetSelection(i);
                PopulateSubsportChoices();
                return;
            }
        }
    }

    // Default to first item if no match
    if (m_newSportChoice->GetCount() > 0) {
        m_newSportChoice->SetSelection(0);
        PopulateSubsportChoices();
    }
}

void ProductEditorPanel::PopulateSubsportChoices() {
    using namespace darauble::metadata;

    m_newSubsportChoice->Clear();

    // Update icon font in the combo box if loaded
    if (m_iconFontLoaded) {
        m_newSubsportChoice->SetIconFont(m_iconFont);
    }

    // Get selected sport ID
    int selection = m_newSportChoice->GetSelection();
    if (selection == wxNOT_FOUND) {
        return;
    }

    uint8_t sportId = (uint8_t)(uintptr_t)m_newSportChoice->GetClientData(selection);

    // Get parent sport metadata for Generic subsport
    std::string parentSportName = "";
    std::string parentSportIcon = "";
    auto parentSportIt = Sports::sportMetadata.find(sportId);
    if (parentSportIt != Sports::sportMetadata.end()) {
        parentSportName = parentSportIt->second.name;
        parentSportIcon = parentSportIt->second.iconChar;
    }

    // Get allowed subsports for this sport
    auto allowedSubsports = Sports::getAllowedSubsports(sportId);

    // Build display list
    std::vector<std::pair<uint8_t, std::string>> subsportsList;
    for (uint8_t subsportId : allowedSubsports) {
        auto it = Sports::subSportMetadata.find(subsportId);
        if (it != Sports::subSportMetadata.end()) {
            std::string displayName;

            // Special case: Generic subsport (0) shows parent sport name
            if (subsportId == FIT_SUB_SPORT_GENERIC) {
                displayName = parentSportIcon + " " + parentSportName;
            } else {
                displayName = it->second.iconChar + " " + it->second.name;
            }

            if (m_showSportCodes) {
                displayName += " (" + std::to_string((int)subsportId) + ")";
            }
            subsportsList.push_back({subsportId, displayName});
        }
    }

    // Sort by name
    std::sort(subsportsList.begin(), subsportsList.end(),
              [](const auto& a, const auto& b) { return a.second < b.second; });

    // Add to choice control
    for (const auto& [id, name] : subsportsList) {
        m_newSubsportChoice->Append(name, (void*)(uintptr_t)id);
    }

    // Pre-select current subsport if available and valid for this sport
    if (m_currentSubsportId != FIT_SUB_SPORT_INVALID) {
        for (size_t i = 0; i < m_newSubsportChoice->GetCount(); i++) {
            uint8_t id = (uint8_t)(uintptr_t)m_newSubsportChoice->GetClientData(i);
            if (id == m_currentSubsportId) {
                m_newSubsportChoice->SetSelection(i);
                return;
            }
        }
    }

    // Default to first item if no match
    if (m_newSubsportChoice->GetCount() > 0) {
        m_newSubsportChoice->SetSelection(0);
    }
}

void ProductEditorPanel::OnSportSelected(wxCommandEvent& event) {
    PopulateSubsportChoices();
}

void ProductEditorPanel::OnApplySport(wxCommandEvent& event) {
    if (!m_hasSelection || m_currentFilePath.empty()) {
        wxMessageBox("No file selected", "Error", wxOK | wxICON_ERROR, this);
        return;
    }

    int sportSelection = m_newSportChoice->GetSelection();
    int subsportSelection = m_newSubsportChoice->GetSelection();

    if (sportSelection == wxNOT_FOUND || subsportSelection == wxNOT_FOUND) {
        wxMessageBox("Please select both sport and subsport", "Error", wxOK | wxICON_ERROR, this);
        return;
    }

    uint8_t newSportId = (uint8_t)(uintptr_t)m_newSportChoice->GetClientData(sportSelection);
    uint8_t newSubsportId = (uint8_t)(uintptr_t)m_newSubsportChoice->GetClientData(subsportSelection);

    try {
        // Use SportReplacer to modify the file
        darauble::BinaryMapper mapper(m_currentFilePath.c_str());
        mapper.parse();

        if (!mapper.isParsed()) {
            wxMessageBox("Failed to parse file", "Error", wxOK | wxICON_ERROR, this);
            return;
        }

        // Create sport replacer and perform replacement
        darauble::SportReplacer replacer(mapper);
        replacer.setSport(newSportId);
        replacer.setSubSport(newSubsportId);

        auto result = replacer.replace();

        if (!result.success) {
            wxMessageBox(wxString::Format("Error: %s", result.errorMessage),
                        "Error", wxOK | wxICON_ERROR, this);
            return;
        }

        // Save the modified file
        mapper.writeCRC();
        mapper.save(m_currentFilePath);

        // Reload to show updated values
        LoadFile(m_currentFilePath);

        wxMessageBox(wxString::Format("Successfully replaced sport/subsport!\nNew Sport: %s\nNew Subsport: %s\nModifications: %d sport, %d subsport fields",
                    m_newSportChoice->GetString(m_newSportChoice->GetSelection()),
                    m_newSubsportChoice->GetString(m_newSubsportChoice->GetSelection()),
                    result.sportFieldsModified,
                    result.subSportFieldsModified),
                    "Success", wxOK | wxICON_INFORMATION, this);

    } catch (const std::exception& e) {
        wxMessageBox(wxString::Format("Error applying sport change: %s", e.what()),
                    "Error", wxOK | wxICON_ERROR, this);
    }
}

void ProductEditorPanel::UpdateCurrentSportDisplay() {
    using namespace darauble::metadata;

    // Update icon font if loaded
    if (m_iconFontLoaded) {
        m_currentSportValue->SetIconFont(m_iconFont);
        m_currentSubsportValue->SetIconFont(m_iconFont);
    }

    if (m_currentSportId != FIT_SPORT_INVALID) {
        // Get sport friendly name from metadata
        std::string sportName = "Unknown";
        std::string sportIcon = "";

        auto it = Sports::sportMetadata.find(m_currentSportId);
        if (it != Sports::sportMetadata.end()) {
            sportName = it->second.name;
            sportIcon = it->second.iconChar;
        }

        std::string sportDisplay = sportIcon + " " + sportName;
        if (m_showSportCodes) {
            sportDisplay += " (" + std::to_string((int)m_currentSportId) + ")";
        }
        m_currentSportValue->SetLabel(sportDisplay);
    } else {
        m_currentSportValue->SetLabel("-");
    }

    if (m_currentSubsportId != FIT_SUB_SPORT_INVALID) {
        // Get subsport friendly name from metadata
        std::string subsportName = "Unknown";
        std::string subsportIcon = "";

        // Special case: Generic subsport (0) shows parent sport name
        if (m_currentSubsportId == FIT_SUB_SPORT_GENERIC && m_currentSportId != FIT_SPORT_INVALID) {
            // Get parent sport name and icon
            auto parentSportIt = Sports::sportMetadata.find(m_currentSportId);
            if (parentSportIt != Sports::sportMetadata.end()) {
                subsportName = parentSportIt->second.name;
                subsportIcon = parentSportIt->second.iconChar;
            }
        } else {
            auto it = Sports::subSportMetadata.find(m_currentSubsportId);
            if (it != Sports::subSportMetadata.end()) {
                subsportName = it->second.name;
                subsportIcon = it->second.iconChar;
            }
        }

        std::string subsportDisplay = subsportIcon + " " + subsportName;
        if (m_showSportCodes) {
            subsportDisplay += " (" + std::to_string((int)m_currentSubsportId) + ")";
        }
        m_currentSubsportValue->SetLabel(subsportDisplay);
    } else {
        m_currentSubsportValue->SetLabel("-");
    }
}

void ProductEditorPanel::OnShowSportCodesToggle(wxCommandEvent& event) {
    m_showSportCodes = m_showSportCodesCheckBox->GetValue();

    // Refresh displays
    UpdateCurrentSportDisplay();
    PopulateSportChoices();
    PopulateSubsportChoices();
}
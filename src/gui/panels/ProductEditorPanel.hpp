#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif
#include <wx/listctrl.h>
#include <wx/spinctrl.h>
#include <wx/choice.h>
#include <wx/odcombo.h>
#include <wx/font.h>
#include <cstdint>
#include <vector>
#include <string>
#include "../interfaces/IActivityPanel.hpp"

class ShortenEditorPanel;
class TrackReplaceEditorPanel;

struct FavoriteProduct {
    int id;
    std::string name;
};

// Custom static text that renders icon + text with different fonts
class SportStaticText : public wxWindow {
public:
    SportStaticText(wxWindow* parent, wxWindowID id, const wxFont& iconFont)
        : wxWindow(parent, id, wxDefaultPosition, wxDefaultSize),
          m_iconFont(iconFont),
          m_textFont(GetFont()),
          m_iconChar(""),
          m_textPart("") {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        Bind(wxEVT_PAINT, &SportStaticText::OnPaint, this);
    }

    void SetIconFont(const wxFont& font) {
        m_iconFont = font;
        Refresh();
    }

    void SetLabel(const wxString& label) override {
        // Extract icon character (first character before space)
        size_t spacePos = label.find(' ');
        if (spacePos != wxString::npos) {
            m_iconChar = label.substr(0, spacePos);
            m_textPart = label.substr(spacePos + 1);
        } else {
            m_iconChar = "";
            m_textPart = label;
        }
        InvalidateBestSize();
        Refresh();
    }

    wxString GetLabel() const override {
        if (!m_iconChar.IsEmpty()) {
            return m_iconChar + " " + m_textPart;
        }
        return m_textPart;
    }

    wxSize DoGetBestSize() const override {
        wxClientDC dc(const_cast<SportStaticText*>(this));

        int totalWidth = 0;
        int maxHeight = 0;

        // Measure icon (this is what determines the height when a large icon font is used)
        if (!m_iconChar.IsEmpty() && m_iconFont.IsOk()) {
            dc.SetFont(m_iconFont);
            wxSize iconSize = dc.GetTextExtent(m_iconChar);
            totalWidth += iconSize.GetWidth() + 4;
            maxHeight = wxMax(maxHeight, iconSize.GetHeight());
        }

        // Measure text
        dc.SetFont(m_textFont);
        wxSize textSize = dc.GetTextExtent(m_textPart);
        totalWidth += textSize.GetWidth();
        maxHeight = wxMax(maxHeight, textSize.GetHeight());

        return wxSize(totalWidth + 4, maxHeight + 4);
    }

protected:
    void OnPaint(wxPaintEvent& event) {
        wxPaintDC dc(this);
        dc.SetBackground(wxBrush(GetBackgroundColour()));
        dc.Clear();

        int x = 0;
        int y = (GetSize().GetHeight() - dc.GetCharHeight()) / 2;

        // Draw icon with icon font
        if (!m_iconChar.IsEmpty() && m_iconFont.IsOk()) {
            dc.SetFont(m_iconFont);
            dc.SetTextForeground(*wxBLACK);
            dc.DrawText(m_iconChar, x, y);

            // Get width of icon to offset text
            wxSize iconSize = dc.GetTextExtent(m_iconChar);
            x += iconSize.GetWidth() + 4;
        }

        // Draw text with normal font
        dc.SetFont(m_textFont);
        dc.SetTextForeground(*wxBLACK);
        dc.DrawText(m_textPart, x, y);
    }

private:
    wxFont m_iconFont;
    wxFont m_textFont;
    wxString m_iconChar;
    wxString m_textPart;
};

// Custom combo box that renders icon + text with different fonts
class SportComboBox : public wxOwnerDrawnComboBox {
public:
    SportComboBox(wxWindow* parent, wxWindowID id, const wxFont& iconFont)
        : wxOwnerDrawnComboBox(parent, id, wxEmptyString, wxDefaultPosition,
                               wxDefaultSize, 0, nullptr, wxCB_READONLY),
          m_iconFont(iconFont),
          m_textFont(GetFont()) {}

    void SetIconFont(const wxFont& font) {
        m_iconFont = font;
    }

protected:
    virtual void OnDrawItem(wxDC& dc, const wxRect& rect, int item, int flags) const override {
        if (item == wxNOT_FOUND) return;

        wxString text = GetString(item);
        if (text.IsEmpty()) return;

        // Extract icon character (first character before space)
        wxString iconChar;
        wxString textPart;
        size_t spacePos = text.find(' ');
        if (spacePos != wxString::npos) {
            iconChar = text.substr(0, spacePos);
            textPart = text.substr(spacePos + 1);
        } else {
            textPart = text;
        }

        // Clear background and set colors
        if (flags & wxODCB_PAINTING_CONTROL) {
            // Painting the control itself (not dropdown)
            dc.SetBackground(wxBrush(GetBackgroundColour()));
            dc.SetTextForeground(*wxBLACK);  // Force black text
        } else if (flags & wxODCB_PAINTING_SELECTED) {
            // Painting selected item in dropdown
            dc.SetBackground(wxBrush(wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHT)));
            dc.SetTextForeground(wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHTTEXT));
        } else {
            // Painting unselected item in dropdown
            dc.SetBackground(wxBrush(GetBackgroundColour()));
            dc.SetTextForeground(*wxBLACK);  // Force black text
        }
        dc.Clear();

        int x = rect.x + 4;
        int y = rect.y + (rect.height - dc.GetCharHeight()) / 2;

        // Draw icon with icon font
        if (!iconChar.IsEmpty() && m_iconFont.IsOk()) {
            dc.SetFont(m_iconFont);
            dc.DrawText(iconChar, x, y);

            // Get width of icon to offset text
            wxSize iconSize = dc.GetTextExtent(iconChar);
            x += iconSize.GetWidth() + 4;
        }

        // Draw text with normal font
        dc.SetFont(m_textFont);
        dc.DrawText(textPart, x, y);
    }

    virtual wxCoord OnMeasureItem(size_t item) const override {
        return FromDIP(24); // Height for each item
    }

    virtual wxCoord OnMeasureItemWidth(size_t item) const override {
        return -1; // Use default width
    }

private:
    wxFont m_iconFont;
    wxFont m_textFont;
};

class ProductEditorPanel : public wxPanel, public IActivityPanel {
public:
    ProductEditorPanel(wxWindow* parent);
    virtual ~ProductEditorPanel() = default;

    // IActivityPanel interface
    void OnTabActivated(const std::string& activityFilePath) override;
    void OnTabDeactivated() override;

    void LoadFile(const std::string& filePath);
    void ClearSelection();

private:
    void CreateLayout();
    void LoadIconFont();
    void PopulateSportChoices();
    void PopulateSubsportChoices();
    void OnApply(wxCommandEvent& event);
    void OnAddFavorite(wxCommandEvent& event);
    void OnFavoriteSelected(wxListEvent& event);
    void OnSportSelected(wxCommandEvent& event);
    void OnApplySport(wxCommandEvent& event);
    void OnShowSportCodesToggle(wxCommandEvent& event);
    void UpdateCurrentProductDisplay();
    void UpdateCurrentSportDisplay();
    void UpdateActivityHeader();
    void LoadFavoriteProducts();
    void SaveFavoriteProducts();

    // UI components - Product Editor
    wxBoxSizer* m_mainSizer;

    // UI components - Activity header (name, icon, date, file name)
    wxStaticText* m_activityTitleText;
    SportStaticText* m_activityHeaderText;

    wxStaticText* m_titleLabel;
    wxStaticText* m_filePathLabel;
    wxStaticText* m_filePathValue;
    wxStaticText* m_currentProductLabel;
    wxStaticText* m_currentProductValue;
    wxStaticText* m_newProductLabel;
    wxSpinCtrl* m_newProductInput;
    wxButton* m_applyButton;
    wxStaticText* m_favoriteNameLabel;
    wxTextCtrl* m_favoriteNameInput;
    wxButton* m_addFavoriteButton;
    wxListCtrl* m_favoritesList;

    // UI components - Sports Editor
    wxCheckBox* m_showSportCodesCheckBox;
    wxStaticText* m_currentSportLabel;
    SportStaticText* m_currentSportValue;
    wxStaticText* m_currentSubsportLabel;
    SportStaticText* m_currentSubsportValue;
    wxStaticText* m_newSportLabel;
    SportComboBox* m_newSportChoice;
    wxStaticText* m_newSubsportLabel;
    SportComboBox* m_newSubsportChoice;
    wxButton* m_applySportButton;

    // UI components - Shorten Activity editor
    ShortenEditorPanel* m_shortenPanel;

    // UI components - Replace Track (GPX / move) editor
    TrackReplaceEditorPanel* m_trackPanel;

    // Data
    std::string m_currentFilePath;
    int m_currentProductId;
    uint8_t m_currentSportId;
    uint8_t m_currentSubsportId;
    bool m_hasSelection;
    std::vector<FavoriteProduct> m_favoriteProducts;
    wxFont m_iconFont;
    wxFont m_headerIconFont;  // Larger icon font for the activity header (matches ActivityDetailsPanel)
    bool m_iconFontLoaded;
    bool m_showSportCodes;
    
    // Events
    wxDECLARE_EVENT_TABLE();
};
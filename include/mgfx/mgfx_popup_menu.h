#pragma once

/**
 * @ingroup Dialogs
 * @file mgfx_popup_menu.h
 * @brief Native popup/context menu support
 */

#include "mgfx_dialogs_types.h"
#include "mgfx_types.h"  // for MGFX_API
#include <memory>
#include <string>
#include <vector>

namespace mgfx::dialogs {

//------------------------------------------------------------------------------
// MenuItem - A single item in a popup menu
//------------------------------------------------------------------------------

struct MenuItem {
    std::string text;
    MenuItemFlags flags = MenuItemFlags::None;
    int tag = -1;
    std::string iconPath;  // Future: macOS 15+ / platform icon support
    std::unique_ptr<PopupMenu> submenu;

    // Default constructor
    MenuItem() = default;

    // Regular item constructor
    explicit MenuItem(std::string text_, MenuItemFlags flags_ = MenuItemFlags::None, int tag_ = -1)
        : text(std::move(text_)), flags(flags_), tag(tag_) {}

    // Item with icon
    MenuItem(std::string text_, std::string icon_, int tag_ = -1)
        : text(std::move(text_)), tag(tag_), iconPath(std::move(icon_)) {}

    // Submenu item constructor
    MenuItem(std::string text_, std::unique_ptr<PopupMenu> submenu_, int tag_ = -1)
        : text(std::move(text_)), tag(tag_), submenu(std::move(submenu_)) {}

    // Move-only due to unique_ptr
    MenuItem(const MenuItem&) = delete;
    MenuItem& operator=(const MenuItem&) = delete;
    MenuItem(MenuItem&&) noexcept = default;
    MenuItem& operator=(MenuItem&&) noexcept = default;

    // Convenience queries
    bool isDisabled() const { return hasFlag(flags, MenuItemFlags::Disabled); }
    bool isChecked() const { return hasFlag(flags, MenuItemFlags::Checked); }
    bool isSeparator() const { return hasFlag(flags, MenuItemFlags::Separator); }
    bool isTitle() const { return hasFlag(flags, MenuItemFlags::Title); }
    bool hasSubmenu() const { return submenu != nullptr; }
    bool isSelectable() const {
        return !isDisabled() && !isSeparator() && !isTitle() && !hasSubmenu();
    }
};

//------------------------------------------------------------------------------
// PopupMenu - A hierarchical popup/context menu
//------------------------------------------------------------------------------

class MGFX_API PopupMenu {
public:
    /// Create an empty popup menu
    PopupMenu() = default;

    /// Create a popup menu with a title
    explicit PopupMenu(std::string title);

    ~PopupMenu() = default;

    // Move-only (contains vector of move-only items)
    PopupMenu(const PopupMenu&) = delete;
    PopupMenu& operator=(const PopupMenu&) = delete;
    PopupMenu(PopupMenu&&) noexcept = default;
    PopupMenu& operator=(PopupMenu&&) noexcept = default;

    //--------------------------------------------------------------------------
    // Menu construction
    //--------------------------------------------------------------------------

    /// Add a regular menu item
    PopupMenu& addItem(std::string text, MenuItemFlags flags = MenuItemFlags::None, int tag = -1);

    /// Add an item with an icon path
    PopupMenu& addItem(std::string text, std::string iconPath, int tag = -1);

    /// Add a separator line
    PopupMenu& addSeparator();

    /// Add a section title (non-selectable header)
    PopupMenu& addTitle(std::string text);

    /// Add a submenu
    PopupMenu& addSubmenu(std::string text, std::unique_ptr<PopupMenu> submenu, int tag = -1);

    /// Add a pre-constructed menu item
    PopupMenu& addItem(MenuItem item);

    /// Clear all items
    void clear();

    //--------------------------------------------------------------------------
    // Menu queries
    //--------------------------------------------------------------------------

    /// Get menu title (may be empty)
    const std::string& title() const { return title_; }

    /// Set menu title
    void setTitle(std::string title) { title_ = std::move(title); }

    /// Get all items (const)
    const std::vector<MenuItem>& items() const { return items_; }

    /// Get all items (mutable)
    std::vector<MenuItem>& items() { return items_; }

    /// Get item by index (const)
    const MenuItem* itemAt(int index) const;

    /// Get item by index (mutable)
    MenuItem* itemAt(int index);

    /// Find item by tag (searches recursively into submenus)
    const MenuItem* itemByTag(int tag) const;

    /// Find item by tag (mutable, recursive)
    MenuItem* itemByTag(int tag);

    /// Number of items
    size_t itemCount() const { return items_.size(); }

    /// Check if menu is empty
    bool empty() const { return items_.empty(); }

    //--------------------------------------------------------------------------
    // Item modification
    //--------------------------------------------------------------------------

    /// Set item checked state by index
    void setChecked(int index, bool checked);

    /// Set item disabled state by index
    void setDisabled(int index, bool disabled);

    /// Implement radio-button behavior: check item at index, uncheck all others
    void setRadioChecked(int index);

    /// Set checked state by tag (searches submenus)
    void setCheckedByTag(int tag, bool checked);

    /// Set disabled state by tag (searches submenus)
    void setDisabledByTag(int tag, bool disabled);

    /// Implement radio-button behavior by tag
    void setRadioCheckedByTag(int tag);

    //--------------------------------------------------------------------------
    // Configuration (IPlug2-inspired features)
    //--------------------------------------------------------------------------

    /// Set prefix style for item numbering
    void setPrefix(MenuPrefix prefix) { prefix_ = prefix; }
    MenuPrefix prefix() const { return prefix_; }

    /// Enable/disable multi-check mode
    void setMultiCheck(bool enabled) { multiCheck_ = enabled; }
    bool multiCheck() const { return multiCheck_; }

    //--------------------------------------------------------------------------
    // Selection state (set by platform implementation after show)
    //--------------------------------------------------------------------------

    /// Set the chosen item index (called by platform code)
    void setChosenItemIdx(int index) { chosenIdx_ = index; }

    /// Get the chosen item index (-1 if none)
    int chosenItemIdx() const { return chosenIdx_; }

    /// Get the chosen item (nullptr if none)
    MenuItem* chosenItem();
    const MenuItem* chosenItem() const;

private:
    std::string title_;
    std::vector<MenuItem> items_;
    MenuPrefix prefix_ = MenuPrefix::None;
    bool multiCheck_ = false;
    int chosenIdx_ = -1;
};

//------------------------------------------------------------------------------
// PopupMenuBuilder - Fluent builder for popup menus
//------------------------------------------------------------------------------

class MGFX_API PopupMenuBuilder {
public:
    /// Create a builder for an untitled menu
    PopupMenuBuilder();

    /// Create a builder for a titled menu
    explicit PopupMenuBuilder(std::string title);

    ~PopupMenuBuilder();

    // Move-only
    PopupMenuBuilder(const PopupMenuBuilder&) = delete;
    PopupMenuBuilder& operator=(const PopupMenuBuilder&) = delete;
    PopupMenuBuilder(PopupMenuBuilder&&) noexcept;
    PopupMenuBuilder& operator=(PopupMenuBuilder&&) noexcept;

    /// Add a regular item
    PopupMenuBuilder& item(std::string text, int tag = -1);

    /// Add an item with icon
    PopupMenuBuilder& item(std::string text, std::string iconPath, int tag = -1);

    /// Add a disabled item
    PopupMenuBuilder& disabledItem(std::string text, int tag = -1);

    /// Add a checked item
    PopupMenuBuilder& checkedItem(std::string text, int tag = -1);

    /// Add a separator
    PopupMenuBuilder& separator();

    /// Add a section title
    PopupMenuBuilder& title(std::string text);

    /// Begin a submenu (subsequent items go into submenu until endSubmenu)
    PopupMenuBuilder& beginSubmenu(std::string text, int tag = -1);

    /// End current submenu and return to parent menu
    PopupMenuBuilder& endSubmenu();

    /// Set prefix style
    PopupMenuBuilder& prefix(MenuPrefix p);

    /// Set multi-check mode
    PopupMenuBuilder& multiCheck(bool enabled = true);

    /// Build and return the completed menu
    std::unique_ptr<PopupMenu> build();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mgfx::dialogs

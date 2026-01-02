#include "mgfx_popup_menu.h"
#include <stack>

namespace mgfx::dialogs {

//------------------------------------------------------------------------------
// PopupMenu implementation
//------------------------------------------------------------------------------

PopupMenu::PopupMenu(std::string title)
    : title_(std::move(title)) {}

PopupMenu& PopupMenu::addItem(std::string text, MenuItemFlags flags, int tag) {
    items_.emplace_back(std::move(text), flags, tag);
    return *this;
}

PopupMenu& PopupMenu::addItem(std::string text, std::string iconPath, int tag) {
    items_.emplace_back(std::move(text), std::move(iconPath), tag);
    return *this;
}

PopupMenu& PopupMenu::addSeparator() {
    MenuItem item;
    item.flags = MenuItemFlags::Separator;
    items_.push_back(std::move(item));
    return *this;
}

PopupMenu& PopupMenu::addTitle(std::string text) {
    items_.emplace_back(std::move(text), MenuItemFlags::Title, -1);
    return *this;
}

PopupMenu& PopupMenu::addSubmenu(std::string text, std::unique_ptr<PopupMenu> submenu, int tag) {
    items_.emplace_back(std::move(text), std::move(submenu), tag);
    return *this;
}

PopupMenu& PopupMenu::addItem(MenuItem item) {
    items_.push_back(std::move(item));
    return *this;
}

void PopupMenu::clear() {
    items_.clear();
    chosenIdx_ = -1;
}

const MenuItem* PopupMenu::itemAt(int index) const {
    if (index >= 0 && static_cast<size_t>(index) < items_.size()) {
        return &items_[static_cast<size_t>(index)];
    }
    return nullptr;
}

MenuItem* PopupMenu::itemAt(int index) {
    if (index >= 0 && static_cast<size_t>(index) < items_.size()) {
        return &items_[static_cast<size_t>(index)];
    }
    return nullptr;
}

const MenuItem* PopupMenu::itemByTag(int tag) const {
    for (const auto& item : items_) {
        if (item.tag == tag) {
            return &item;
        }
        if (item.submenu) {
            if (const MenuItem* found = item.submenu->itemByTag(tag)) {
                return found;
            }
        }
    }
    return nullptr;
}

MenuItem* PopupMenu::itemByTag(int tag) {
    for (auto& item : items_) {
        if (item.tag == tag) {
            return &item;
        }
        if (item.submenu) {
            if (MenuItem* found = item.submenu->itemByTag(tag)) {
                return found;
            }
        }
    }
    return nullptr;
}

void PopupMenu::setChecked(int index, bool checked) {
    if (MenuItem* item = itemAt(index)) {
        if (checked) {
            item->flags |= MenuItemFlags::Checked;
        } else {
            item->flags = static_cast<MenuItemFlags>(
                static_cast<uint32_t>(item->flags) & ~static_cast<uint32_t>(MenuItemFlags::Checked)
            );
        }
    }
}

void PopupMenu::setDisabled(int index, bool disabled) {
    if (MenuItem* item = itemAt(index)) {
        if (disabled) {
            item->flags |= MenuItemFlags::Disabled;
        } else {
            item->flags = static_cast<MenuItemFlags>(
                static_cast<uint32_t>(item->flags) & ~static_cast<uint32_t>(MenuItemFlags::Disabled)
            );
        }
    }
}

void PopupMenu::setRadioChecked(int index) {
    for (size_t i = 0; i < items_.size(); ++i) {
        setChecked(static_cast<int>(i), static_cast<int>(i) == index);
    }
}

void PopupMenu::setCheckedByTag(int tag, bool checked) {
    if (MenuItem* item = itemByTag(tag)) {
        if (checked) {
            item->flags |= MenuItemFlags::Checked;
        } else {
            item->flags = static_cast<MenuItemFlags>(
                static_cast<uint32_t>(item->flags) & ~static_cast<uint32_t>(MenuItemFlags::Checked)
            );
        }
    }
}

void PopupMenu::setDisabledByTag(int tag, bool disabled) {
    if (MenuItem* item = itemByTag(tag)) {
        if (disabled) {
            item->flags |= MenuItemFlags::Disabled;
        } else {
            item->flags = static_cast<MenuItemFlags>(
                static_cast<uint32_t>(item->flags) & ~static_cast<uint32_t>(MenuItemFlags::Disabled)
            );
        }
    }
}

namespace {
    void uncheckAllRecursive(PopupMenu& menu) {
        for (auto& item : menu.items()) {
            item.flags = static_cast<MenuItemFlags>(
                static_cast<uint32_t>(item.flags) & ~static_cast<uint32_t>(MenuItemFlags::Checked)
            );
            if (item.submenu) {
                uncheckAllRecursive(*item.submenu);
            }
        }
    }
}

void PopupMenu::setRadioCheckedByTag(int tag) {
    // First, uncheck all items recursively
    uncheckAllRecursive(*this);
    // Then check the one with the matching tag
    setCheckedByTag(tag, true);
}

MenuItem* PopupMenu::chosenItem() {
    return itemAt(chosenIdx_);
}

const MenuItem* PopupMenu::chosenItem() const {
    return itemAt(chosenIdx_);
}

//------------------------------------------------------------------------------
// PopupMenuBuilder implementation
//------------------------------------------------------------------------------

struct PopupMenuBuilder::Impl {
    std::stack<std::unique_ptr<PopupMenu>> menuStack;
    std::stack<std::pair<std::string, int>> pendingSubmenus;  // text, tag for parent item

    Impl(std::string title) {
        menuStack.push(std::make_unique<PopupMenu>(std::move(title)));
    }

    PopupMenu& current() {
        return *menuStack.top();
    }
};

PopupMenuBuilder::PopupMenuBuilder()
    : pImpl(std::make_unique<Impl>("")) {}

PopupMenuBuilder::PopupMenuBuilder(std::string title)
    : pImpl(std::make_unique<Impl>(std::move(title))) {}

PopupMenuBuilder::~PopupMenuBuilder() = default;

PopupMenuBuilder::PopupMenuBuilder(PopupMenuBuilder&&) noexcept = default;
PopupMenuBuilder& PopupMenuBuilder::operator=(PopupMenuBuilder&&) noexcept = default;

PopupMenuBuilder& PopupMenuBuilder::item(std::string text, int tag) {
    pImpl->current().addItem(std::move(text), MenuItemFlags::None, tag);
    return *this;
}

PopupMenuBuilder& PopupMenuBuilder::item(std::string text, std::string iconPath, int tag) {
    pImpl->current().addItem(std::move(text), std::move(iconPath), tag);
    return *this;
}

PopupMenuBuilder& PopupMenuBuilder::disabledItem(std::string text, int tag) {
    pImpl->current().addItem(std::move(text), MenuItemFlags::Disabled, tag);
    return *this;
}

PopupMenuBuilder& PopupMenuBuilder::checkedItem(std::string text, int tag) {
    pImpl->current().addItem(std::move(text), MenuItemFlags::Checked, tag);
    return *this;
}

PopupMenuBuilder& PopupMenuBuilder::separator() {
    pImpl->current().addSeparator();
    return *this;
}

PopupMenuBuilder& PopupMenuBuilder::title(std::string text) {
    pImpl->current().addTitle(std::move(text));
    return *this;
}

PopupMenuBuilder& PopupMenuBuilder::beginSubmenu(std::string text, int tag) {
    // Save the text and tag for when we end the submenu
    pImpl->pendingSubmenus.push({std::move(text), tag});
    // Create a new menu for the submenu items
    pImpl->menuStack.push(std::make_unique<PopupMenu>());
    return *this;
}

PopupMenuBuilder& PopupMenuBuilder::endSubmenu() {
    if (pImpl->menuStack.size() > 1 && !pImpl->pendingSubmenus.empty()) {
        // Pop the submenu
        auto submenu = std::move(pImpl->menuStack.top());
        pImpl->menuStack.pop();

        // Get the saved text and tag
        auto [text, tag] = pImpl->pendingSubmenus.top();
        pImpl->pendingSubmenus.pop();

        // Add to parent menu
        pImpl->current().addSubmenu(std::move(text), std::move(submenu), tag);
    }
    return *this;
}

PopupMenuBuilder& PopupMenuBuilder::prefix(MenuPrefix p) {
    pImpl->current().setPrefix(p);
    return *this;
}

PopupMenuBuilder& PopupMenuBuilder::multiCheck(bool enabled) {
    pImpl->current().setMultiCheck(enabled);
    return *this;
}

std::unique_ptr<PopupMenu> PopupMenuBuilder::build() {
    // Close any unclosed submenus
    while (pImpl->menuStack.size() > 1) {
        endSubmenu();
    }
    return std::move(pImpl->menuStack.top());
}

} // namespace mgfx::dialogs

#include "DecoratorPopup.hpp"
#include "Theme.hpp"
#include "Quotes.hpp"
#include "TriggerPresets.hpp"

#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/UndoObject.hpp>
#include <Geode/binding/GameObject.hpp>
#include <cmath>
#include <map>
#include <functional>
#include <array>
#include <algorithm>

using namespace geode::prelude;

namespace {
    constexpr float W = 440.f, H = 300.f;
    // Preview area (in main layer coordinates).
    constexpr float PX = 16.f, PY = 102.f, PW = 408.f, PH = 152.f;
    constexpr float FONT_UP = 2.f;  // labels inside half-scaled rounded sprites are scaled up by this
    constexpr int BORDER_TAG = 7301;

    // Rounded rectangle with a border. Built at 2x and scaled down so corners stay small and crisp.
    // The border is a slightly bigger copy drawn behind (negative z).
    CCScale9Sprite* rounded(float w, float h, float border = 1.5f) {
        auto spr = CCScale9Sprite::create("square02b_001.png", {0, 0, 80, 80});
        spr->setContentSize({w * 2, h * 2});
        spr->setScale(.5f);
        if (border > 0) {
            auto b = CCScale9Sprite::create("square02b_001.png", {0, 0, 80, 80});
            b->setContentSize({w * 2 + border * 4, h * 2 + border * 4});
            b->setPosition({w, h});
            b->setColor({90, 90, 110});
            b->setTag(BORDER_TAG);
            spr->addChild(b, -1);
        }
        return spr;
    }

    void setBorder(CCNode* spr, ccColor3B c) {
        if (auto b = static_cast<CCScale9Sprite*>(spr->getChildByTag(BORDER_TAG))) b->setColor(c);
    }

    CCLabelBMFont* text(char const* str, float scale) {
        auto lbl = CCLabelBMFont::create(str, "chatFont.fnt");
        lbl->setScale(scale);
        return lbl;
    }

    // A rounded button with a centered label. Returns the item; bg and label via out params.
    CCMenuItemSpriteExtra* roundedButton(
        float w, float h, char const* label, float labelScale, CCObject* target, SEL_MenuHandler sel,
        CCScale9Sprite** outBg, CCLabelBMFont** outLabel = nullptr
    ) {
        auto bg = rounded(w, h);
        if (label) {
            auto lbl = text(label, labelScale * FONT_UP);
            lbl->setPosition(bg->getContentSize() / 2);
            bg->addChild(lbl);
            if (outLabel) *outLabel = lbl;
        }
        auto btn = CCMenuItemSpriteExtra::create(bg, target, sel);
        btn->m_scaleMultiplier = 1.06f;
        if (outBg) *outBg = bg;
        return btn;
    }

    ccColor3B mix(ccColor3B a, ccColor3B b, float t) {
        return {
            static_cast<GLubyte>(a.r + (b.r - a.r) * t),
            static_cast<GLubyte>(a.g + (b.g - a.g) * t),
            static_cast<GLubyte>(a.b + (b.b - a.b) * t),
        };
    }
}

DecoratorPopup* DecoratorPopup::create(std::vector<SelectedObject> selection, CCArray* nodes) {
    auto ret = new DecoratorPopup();
    if (ret->init(std::move(selection), nodes)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool DecoratorPopup::init(std::vector<SelectedObject> selection, CCArray* nodes) {
    if (!Popup::init(W, H)) return false;
    m_selection = std::move(selection);
    m_selectedNodes = CCArray::create();
    if (nodes) m_selectedNodes->addObjectsFromArray(nodes);

    // remember the last style the user picked
    m_groupIndex = static_cast<size_t>(Mod::get()->getSavedValue<int64_t>("style-group", 0));
    m_levelIndex = static_cast<size_t>(Mod::get()->getSavedValue<int64_t>("style-level", 0));
    m_style.level = Mod::get()->getSavedValue<bool>("style-is-level", false);
    if (m_groupIndex >= styles::groupCount()) m_groupIndex = 0;
    if (m_levelIndex >= styles::levelCount()) m_levelIndex = 0;
    m_style.index = m_style.level ? m_levelIndex : m_groupIndex;

    // Replace GD's default popup look with our own window.
    m_bgSprite->setVisible(false);
    m_closeBtn->setVisible(false);
    m_closeBtn->setEnabled(false);

    m_window = rounded(W, H, 2.5f);
    m_window->setPosition({W / 2, H / 2});
    m_mainLayer->addChild(m_window, -10);

    // ---- Top bar ----
    m_title = text("AI Decorator", .8f);
    m_title->setAnchorPoint({0, .5f});
    m_title->setPosition({PX + 2, H - 22});
    m_mainLayer->addChild(m_title);

    {
        std::map<std::string, int> counts;
        for (auto const& o : m_selection) {
            auto c = styles::hitboxClass(o);
            counts[c.empty() ? std::string("deco") : c]++;
        }
        std::string sub;
        for (auto const& [c, n] : counts) {
            auto nice = c; std::replace(nice.begin(), nice.end(), '_', ' ');
            sub += fmt::format("{}{} {}", sub.empty() ? "" : ", ", n, nice);
        }
        m_subtitle = text(sub.c_str(), .4f);
    }
    m_subtitle->setAnchorPoint({0, .5f});
    m_subtitle->setPosition({PX + 4 + m_title->getScaledContentWidth() + 6, H - 23});
    m_subtitle->limitLabelWidth(186 - (PX + 4 + m_title->getScaledContentWidth() + 6), .4f, .15f);
    m_mainLayer->addChild(m_subtitle);

    // Tabs
    auto tabDeco = roundedButton(64, 22, 

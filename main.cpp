#include <Geode/Geode.hpp>
#include <Geode/modify/SetGroupIDLayer.hpp>
#include <Geode/modify/FLAlertLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/modify/EffectGameObject.hpp>
#include <Geode/modify/ArtTriggerGameObject.hpp>
#include <Geode/modify/CameraTriggerGameObject.hpp>
#include <Geode/modify/CheckpointGameObject.hpp>
#include <Geode/modify/CountTriggerGameObject.hpp>
#include <Geode/modify/EndTriggerGameObject.hpp>
#include <Geode/modify/EventLinkTrigger.hpp>
#include <Geode/modify/ItemTriggerGameObject.hpp>
#include <Geode/modify/RandTriggerGameObject.hpp>
#include <Geode/modify/SequenceTriggerGameObject.hpp>
#include <Geode/modify/SpawnTriggerGameObject.hpp>
#include <Geode/modify/TimerTriggerGameObject.hpp>
#include <Geode/modify/TransformTriggerGameObject.hpp>
#include <Geode/modify/TriggerControlGameObject.hpp>
#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/binding/ColorChannelSprite.hpp>
#include <Geode/binding/CCMenuItemToggler.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <GUI/CCControlExtension/CCControlColourPicker.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <unordered_map>
#include <numbers>

using namespace geode::prelude;

namespace {
constexpr auto ShiftButton = "group-shifter-shift";
constexpr auto GlowControlsID = "lenzip.trigger-glow/controls";
constexpr auto TintColorKey = "lenzip.trigger-glow/original-color";
constexpr int TintActionTag = 0x54474c57;
constexpr auto GlowOverlayRoot = "lenzip.trigger-glow/overlays";
constexpr unsigned MaxGlowOverlays = 256;

std::vector<int> groupsFor(GameObject* object) {
    std::vector<int> groups;
    if (object->m_groups) {
        for (int i = 0; i < object->m_groupCount && i < static_cast<int>(object->m_groups->size()); ++i) {
            auto group = (*object->m_groups)[i];
            if (group > 0) groups.push_back(group);
        }
    }
    return groups;
}

std::string objectKey(GJGameLevel* level, GameObject* object) {
    auto p = object->getPosition();
    return fmt::format("glow/{}/{}/{}/{}/{:.3f}/{:.3f}",
        level->m_levelName, level->m_levelIndex, level->m_creatorName,
        object->m_objectID, p.x, p.y);
}

ccColor3B groupColor(std::string const& key, int group) {
    auto rgb = Mod::get()->getSavedValue<int>(fmt::format("{}/{}", key, group), 0xffd050);
    return ccc3((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
}

class GlowPicker : public Popup, public cocos2d::extension::ColorPickerDelegate {
    std::string m_key;
    std::vector<int> m_groups;
    int m_group = 0;
    bool m_loading = false;
    cocos2d::extension::CCControlColourPicker* m_wheel = nullptr;
    std::vector<ButtonSprite*> m_buttons;
    Function<void(int, ccColor3B)> m_changed;

    void selectGroup(int group) {
        m_group = group;
        auto color = groupColor(m_key, m_group);
        m_loading = true;
        m_wheel->setColorValue(color);
        m_loading = false;
        for (size_t i = 0; i < m_buttons.size(); ++i) {
            m_buttons[i]->setColor(m_groups[i] == group ? ccc3(255, 235, 164) : ccWHITE);
        }
        Mod::get()->setSavedValue(m_key + "/selected", group);
        m_changed(group, color);
    }

    void onGroup(CCObject* sender) { selectGroup(static_cast<CCNode*>(sender)->getTag()); }

    void colorValueChanged(ccColor3B color) override {
        if (m_loading || !m_group) return;
        int rgb = (int(color.r) << 16) | (int(color.g) << 8) | color.b;
        Mod::get()->setSavedValue(fmt::format("{}/{}", m_key, m_group), rgb);
        m_changed(m_group, color);
    }

    bool setup(std::string key, std::vector<int> groups, int group, Function<void(int, ccColor3B)> changed) {
        if (!Popup::init(310.f, 283.f)) return false;
        m_key = std::move(key);
        m_groups = std::move(groups);
        m_changed = std::move(changed);
        setTitle("Trigger Glow");

        m_wheel = cocos2d::extension::CCControlColourPicker::create();
        if (!m_wheel) return false;
        m_wheel->setPosition({155.f, 164.f});
        m_wheel->setDelegate(this);
        m_mainLayer->addChild(m_wheel);

        auto panel = CCDrawNode::create();
        constexpr float radius = 8.f;
        const std::array<CCPoint, 4> corners{{
            {290.f, 18.f}, {290.f, 68.f}, {20.f, 68.f}, {20.f, 18.f}
        }};
        std::array<CCPoint, 24> outline;
        for (size_t corner = 0; corner < corners.size(); ++corner) {
            for (size_t step = 0; step < 6; ++step) {
                auto angle = (static_cast<float>(corner) - 1.f + step / 5.f) * std::numbers::pi_v<float> / 2.f;
                outline[corner * 6 + step] = corners[corner] + CCPoint{
                    radius * std::cos(angle), radius * std::sin(angle)
                };
            }
        }
        panel->drawPolygon(outline.data(), static_cast<unsigned>(outline.size()),
            ccc4f(.45f, .24f, .14f, 1.f), 0.f, ccc4f(0.f, 0.f, 0.f, 0.f));
        m_mainLayer->addChild(panel);
        for (size_t i = 0; i < m_groups.size(); ++i) {
            auto label = std::to_string(m_groups[i]);
            auto sprite = ButtonSprite::create(label.c_str(), 42, true, "goldFont.fnt", "GJ_button_04.png", 27.f, .67f);
            sprite->setScale(.6f);
            auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(GlowPicker::onGroup));
            button->setPosition({52.f + 51.f * (i % 5), 56.f - 28.f * (i / 5)});
            button->setTag(m_groups[i]);
            m_buttonMenu->addChild(button);
            m_buttons.push_back(sprite);
        }
        selectGroup(group);
        return true;
    }

public:
    static GlowPicker* create(std::string key, std::vector<int> groups, int group, Function<void(int, ccColor3B)> changed) {
        auto popup = new GlowPicker;
        if (popup->setup(std::move(key), std::move(groups), group, std::move(changed))) {
            popup->autorelease();
            return popup;
        }
        delete popup;
        return nullptr;
    }
};

template <class Node>
void flashTint(Node* node, ccColor3B color) {
    if (!node) return;
    auto original = node->getColor();
    if (node->getActionByTag(TintActionTag)) {
        if (auto saved = static_cast<CCInteger*>(node->getUserObject(TintColorKey))) {
            auto rgb = saved->getValue();
            original = ccc3((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
        }
        node->stopActionByTag(TintActionTag);
    }
    int rgb = (int(original.r) << 16) | (int(original.g) << 8) | original.b;
    node->setUserObject(TintColorKey, CCInteger::create(rgb));
    node->setColor(color);
    auto fade = CCTintTo::create(.1f, original.r, original.g, original.b);
    fade->setTag(TintActionTag);
    node->runAction(fade);
}

void copyTransform(CCNode* source, CCNode* copy, CCNode* layer) {
    auto toLayer = [source, layer](CCPoint point) {
        return layer->convertToNodeSpace(source->convertToWorldSpace(point));
    };
    auto origin = toLayer({0.f, 0.f});
    auto x = toLayer({1.f, 0.f}) - origin;
    auto y = toLayer({0.f, 1.f}) - origin;
    copy->setAnchorPoint({0.f, 0.f});
    copy->setAdditionalTransform(CCAffineTransformMake(x.x, x.y, y.x, y.y, origin.x, origin.y));
}

void tintSprite(CCSprite* source, CCNode* overlay, CCNode* layer, ccColor3B color, int tag) {
    auto copy = typeinfo_cast<CCSprite*>(overlay->getChildByTag(tag));
    if (!source || !source->isVisible() || !source->getTexture()) {
        if (copy) copy->setVisible(false);
        return;
    }
    auto frame = source->displayFrame();
    if (!frame) return;
    if (!copy) {
        copy = CCSprite::createWithSpriteFrame(frame);
        if (!copy) return;
        overlay->addChild(copy, 0, tag);
    } else copy->setDisplayFrame(frame);
    copy->stopAllActions();
    copy->setVisible(true);
    copy->setOpacity(255);
    copy->setColor(color);
    copy->setFlipX(source->isFlipX());
    copy->setFlipY(source->isFlipY());
    copyTransform(source, copy, layer);
    copy->runAction(CCFadeOut::create(.1f));
}

void tintTrigger(GJBaseGameLayer* game, GameObject* object, ccColor3B color) {
    if (!game || !object || !game->m_objectLayer) return;
    auto layer = game->m_objectLayer;
    auto root = layer->getChildByID(GlowOverlayRoot);
    if (!root) {
        root = CCNode::create();
        root->setID(GlowOverlayRoot);
        layer->addChild(root, 1000);
    }
    // The key is only an opaque identity while the overlay exists; no object
    // pointer is retained or dereferenced by its expiry action.
    auto key = fmt::format("trigger-{}", fmt::ptr(object));
    auto overlay = root->getChildByID(key);
    if (!overlay) {
        if (root->getChildrenCount() >= MaxGlowOverlays) return;
        overlay = CCNode::create();
        overlay->setID(key);
        root->addChild(overlay);
    }
    overlay->stopAllActions();
    tintSprite(object, overlay, layer, color, 1);
    tintSprite(object->m_colorSprite, overlay, layer, color, 2);
    auto copiedLabel = typeinfo_cast<CCLabelBMFont*>(overlay->getChildByTag(3));
    if (copiedLabel) copiedLabel->setVisible(false);
    if (auto effect = typeinfo_cast<EffectGameObject*>(object); effect && effect->m_objectLabel) {
        auto label = effect->m_objectLabel;
        flashTint(label, color);
        if (label->isVisible() && label->getFntFile()) {
            auto copy = copiedLabel;
            if (!copy) {
                copy = CCLabelBMFont::create(label->getString(), label->getFntFile());
                if (copy) overlay->addChild(copy, 0, 3);
            } else copy->setString(label->getString());
            if (copy) {
                copy->stopAllActions();
                copy->setVisible(true);
                copy->setOpacity(255);
                copy->setColor(color);
                copyTransform(label, copy, layer);
                copy->runAction(CCFadeOut::create(.1f));
            }
        }
    }
    overlay->runAction(CCSequence::create(CCDelayTime::create(.1f), CCRemoveSelf::create(), nullptr));
}

struct SpawnContext {
    GJBaseGameLayer* layer;
    int group;
};
thread_local SpawnContext spawnContext{};
thread_local bool triggerTinted = false;
void flashSpawnedTrigger(GameObject* object, GJBaseGameLayer* layer);
} // namespace

class $modify(GlowGroupPopup, SetGroupIDLayer) {
    friend class GlowAlertLayer;
    struct Fields {
        GameObject* object = nullptr;
        std::string key;
        std::vector<int> groups;
        int selected = 0;
        CCSprite* swatch = nullptr;
        CCLabelBMFont* label = nullptr;
    };

    void refreshGroups() {
        auto& data = *m_fields.operator->();
        data.groups = data.object ? groupsFor(data.object) : std::vector<int>{};
        auto firstGroup = data.groups.empty() ? 0 : data.groups.front();
        data.selected = Mod::get()->getSavedValue<int>(data.key + "/selected", firstGroup);
        if (std::ranges::find(data.groups, data.selected) == data.groups.end()) data.selected = firstGroup;
    }

    void updateGroupIDButtons() {
        SetGroupIDLayer::updateGroupIDButtons();
        if (m_fields->swatch) {
            refreshGroups();
            updateSwatch(m_fields->selected, groupColor(m_fields->key, m_fields->selected));
        }
    }

    CCPoint nodeCenter(CCNode* node) {
        return convertToNodeSpace(node->convertToWorldSpace(node->getContentSize() / 2.f));
    }

    void findReferenceControls(CCNode* node, CCLabelBMFont*& preview, CCLabelBMFont*& playback,
                               std::vector<CCMenuItemToggler*>& toggles) {
        if (auto label = typeinfo_cast<CCLabelBMFont*>(node)) {
            auto caption = std::string_view(label->getString());
            if (caption == "Preview" || caption == "PREVIEW") preview = label;
            if (caption == "Playback" || caption == "PLAYBACK") playback = label;
        }
        if (auto toggle = typeinfo_cast<CCMenuItemToggler*>(node)) toggles.push_back(toggle);
        for (auto child : node->getChildrenExt()) {
            findReferenceControls(child, preview, playback, toggles);
        }
    }

    CCMenuItemToggler* checkboxBelow(CCLabelBMFont* label, std::vector<CCMenuItemToggler*> const& toggles) {
        if (!label) return nullptr;
        auto center = nodeCenter(label);
        CCMenuItemToggler* closest = nullptr;
        float bestGap = 40.f;
        for (auto toggle : toggles) {
            auto point = nodeCenter(toggle);
            auto gap = center.y - point.y;
            if (std::abs(center.x - point.x) < 12.f && gap > 0.f && gap < bestGap) {
                closest = toggle;
                bestGap = gap;
            }
        }
        return closest;
    }

    void addGlowControls() {
        if (getChildByIDRecursive(GlowControlsID)) return;
        auto shift = getChildByIDRecursive(ShiftButton);

        auto& data = *m_fields.operator->();
        auto editor = LevelEditorLayer::get();
        if (editor && editor->m_level && (!m_targetObjects || m_targetObjects->count() <= 1)) {
            data.object = m_targetObject;
            if (!data.object && m_targetObjects && m_targetObjects->count() == 1) {
                data.object = static_cast<GameObject*>(m_targetObjects->objectAtIndex(0));
            }
            if (data.object) data.key = objectKey(editor->m_level, data.object);
        }
        refreshGroups();

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});

        CCLabelBMFont* preview = nullptr;
        CCLabelBMFont* playback = nullptr;
        std::vector<CCMenuItemToggler*> toggles;
        findReferenceControls(this, preview, playback, toggles);
        auto previewBox = checkboxBelow(preview, toggles);
        auto playbackBox = checkboxBelow(playback, toggles);
        auto viewport = CCDirector::sharedDirector()->getWinSize();
        auto center = convertToNodeSpace(CCPoint{viewport.width / 2.f, viewport.height / 2.f});
        auto rightX = preview ? nodeCenter(preview).x : center.x + viewport.width * .43f;
        auto pos = shift ? nodeCenter(shift) : CCPoint{2.f * center.x - rightX, center.y + 96.f};
        auto move = getChildByIDRecursive("group-shifter-move");
        auto rowStep = move && shift ? std::abs(nodeCenter(move).y - nodeCenter(shift).y) : 30.f;
        if (rowStep < 1.f) rowStep = 30.f;
        auto headingY = preview ? nodeCenter(preview).y : pos.y - 3.85f * rowStep;
        auto toggleY = previewBox ? nodeCenter(previewBox).y : pos.y - 4.41f * rowStep;
        auto swatchY = playbackBox ? nodeCenter(playbackBox).y : pos.y - 5.68f * rowStep;

        auto box = ColorChannelSprite::create();
        if (!box) return;
        box->setScale(.62f);
        data.swatch = box;
        auto size = box->getContentSize();
        data.label = CCLabelBMFont::create("", "bigFont.fnt");
        data.label->setScale(.64f);
        data.label->setPosition(size / 2.f);
        box->addChild(data.label);
        updateSwatch(data.selected, groupColor(data.key, data.selected));

        auto toggle = CCMenuItemToggler::createWithStandardSprites(this, menu_selector(GlowGroupPopup::onGlowToggle), .65f);
        toggle->toggle(Mod::get()->getSavedValue<bool>(data.key + "/enabled", false));
        auto header = CCLabelBMFont::create("Trig glow", "goldFont.fnt");
        float headingScale = .32f;
        if (preview) {
            auto origin = convertToNodeSpace(preview->convertToWorldSpace({0.f, 0.f}));
            auto unit = convertToNodeSpace(preview->convertToWorldSpace({0.f, 1.f}));
            headingScale = std::abs(unit.y - origin.y);
        }
        header->setScale(headingScale);
        header->setPosition({pos.x, headingY});
        addChild(header, 10);
        toggle->setPosition({pos.x, toggleY});
        menu->addChild(toggle);
        auto button = CCMenuItemSpriteExtra::create(box, this, menu_selector(GlowGroupPopup::onGlowPicker));
        button->setID(GlowControlsID);
        button->setPosition({pos.x, swatchY});
        menu->addChild(button);
        addChild(menu, 10);
        if (data.key.empty()) toggle->setEnabled(false);
    }

    void updateSwatch(int group, ccColor3B color) {
        m_fields->selected = group;
        m_fields->swatch->setColor(group == 0 ? ccc3(110, 110, 110) : color);
        m_fields->label->setString(std::to_string(group).c_str());
    }

    void onGlowToggle(CCObject* sender) {
        auto toggle = static_cast<CCMenuItemToggler*>(sender);
        Mod::get()->setSavedValue(m_fields->key + "/enabled", !toggle->isToggled());
    }

    void onGlowPicker(CCObject*) {
        refreshGroups();
        updateSwatch(m_fields->selected, groupColor(m_fields->key, m_fields->selected));
        if (m_fields->groups.empty()) {
            FLAlertLayer::create("Trigger Glow", "Add a group ID to this trigger first.", "OK")->show();
            return;
        }
        Ref<SetGroupIDLayer> popup = this;
        auto picker = GlowPicker::create(m_fields->key, m_fields->groups, m_fields->selected,
            [popup](int group, ccColor3B color) {
                static_cast<GlowGroupPopup*>(popup.data())->updateSwatch(group, color);
            });
        if (picker) picker->show();
    }
};

class $modify(GlowAlertLayer, FLAlertLayer) {
    void show() {
        FLAlertLayer::show();
        if (auto popup = typeinfo_cast<SetGroupIDLayer*>(this)) {
            Ref<SetGroupIDLayer> retained = popup;
            queueInMainThread([retained] {
                if (retained->getParent()) {
                    static_cast<GlowGroupPopup*>(retained.data())->addGlowControls();
                }
            });
        }
    }
};

class $modify(GlowSpawnLayer, GJBaseGameLayer) {
    void spawnGroup(int group, bool ordered, double delay, std::vector<int> const& remapKeys, int triggerID, int controlID) {
        auto previous = spawnContext;
        spawnContext = {this, group};
        GJBaseGameLayer::spawnGroup(group, ordered, delay, remapKeys, triggerID, controlID);
        spawnContext = previous;
    }

    void spawnObject(GameObject* object, double delay, std::vector<int> const& remapKeys) {
        auto alreadyTinted = std::exchange(triggerTinted, false);
        GJBaseGameLayer::spawnObject(object, delay, remapKeys);
        if (!triggerTinted && object && object->m_isTrigger) flashSpawnedTrigger(object, this);
        triggerTinted = alreadyTinted;
    }
};

namespace {
void flashSpawnedTrigger(GameObject* object, GJBaseGameLayer* layer) {
    if (!object || !layer) return;
    auto group = spawnContext.group;
    if (!group || spawnContext.layer != layer || !typeinfo_cast<LevelEditorLayer*>(layer) ||
        !layer->m_level || !object->getParent()) return;
    auto groups = groupsFor(object);
    if (std::ranges::find(groups, group) == groups.end()) return;
    auto key = objectKey(layer->m_level, object);
    if (Mod::get()->getSavedValue<bool>(key + "/enabled", false)) {
        auto color = groupColor(key, group);
        tintTrigger(layer, object, color);
        triggerTinted = true;
    }
}
}

namespace {
thread_local GameObject* firingTrigger = nullptr;

struct TriggerScope {
    GameObject* previous;
    TriggerScope(GameObject* object, GJBaseGameLayer* layer)
        : previous(std::exchange(firingTrigger, object)) {
        if (previous != object) flashSpawnedTrigger(object, layer);
    }
    ~TriggerScope() { firingTrigger = previous; }
};
}

class $modify(GlowEditorPlayback, LevelEditorLayer) {
    struct Fields {
        std::unordered_map<EffectGameObject*, std::deque<int>> delayedGroups;
    };

    void addDelayedSpawn(EffectGameObject* object, float delay) {
        LevelEditorLayer::addDelayedSpawn(object, delay);
        if (object && spawnContext.layer == this && spawnContext.group > 0) {
            m_fields->delayedGroups[object].push_back(spawnContext.group);
        }
    }

    void onStopPlaytest() {
        if (m_objectLayer) m_objectLayer->removeChildByID(GlowOverlayRoot);
        LevelEditorLayer::onStopPlaytest();
        m_fields->delayedGroups.clear();
    }

    void spawnGroupPreview(int group, float xPos, float delay, float currentTime, float playTime, float boundTime, bool ordered, bool active) {
        auto previous = spawnContext;
        spawnContext = {this, group};
        LevelEditorLayer::spawnGroupPreview(group, xPos, delay, currentTime, playTime, boundTime, ordered, active);
        spawnContext = previous;
    }

    bool activateTriggerEffect(EffectGameObject* object, float currentTime, float playTime, float boundTime, bool active) {
        auto result = LevelEditorLayer::activateTriggerEffect(object, currentTime, playTime, boundTime, active);
        if (!object) return result;
        if (spawnContext.layer == this && spawnContext.group > 0) {
            flashSpawnedTrigger(object, this);
        } else if (auto it = m_fields->delayedGroups.find(object); it != m_fields->delayedGroups.end()) {
            auto group = it->second.front();
            it->second.pop_front();
            if (it->second.empty()) m_fields->delayedGroups.erase(it);
            auto previous = spawnContext;
            spawnContext = {this, group};
            flashSpawnedTrigger(object, this);
            spawnContext = previous;
        }
        return result;
    }
};

// Each concrete trigger overrides the game's virtual dispatch independently.
#define GLOW_TRIGGER_HOOK(TriggerType) \
    class $modify(Glow##TriggerType, TriggerType) { \
        void triggerObject(GJBaseGameLayer* layer, int uniqueID, std::vector<int> const* remapKeys) { \
            TriggerType::triggerObject(layer, uniqueID, remapKeys); \
            TriggerScope glow(this, layer); \
        } \
    };
GLOW_TRIGGER_HOOK(EffectGameObject)
GLOW_TRIGGER_HOOK(ArtTriggerGameObject)
GLOW_TRIGGER_HOOK(CameraTriggerGameObject)
GLOW_TRIGGER_HOOK(CheckpointGameObject)
GLOW_TRIGGER_HOOK(CountTriggerGameObject)
GLOW_TRIGGER_HOOK(EndTriggerGameObject)
GLOW_TRIGGER_HOOK(EventLinkTrigger)
GLOW_TRIGGER_HOOK(ItemTriggerGameObject)
GLOW_TRIGGER_HOOK(RandTriggerGameObject)
GLOW_TRIGGER_HOOK(SequenceTriggerGameObject)
GLOW_TRIGGER_HOOK(SpawnTriggerGameObject)
GLOW_TRIGGER_HOOK(TimerTriggerGameObject)
GLOW_TRIGGER_HOOK(TransformTriggerGameObject)
GLOW_TRIGGER_HOOK(TriggerControlGameObject)
#undef GLOW_TRIGGER_HOOK



















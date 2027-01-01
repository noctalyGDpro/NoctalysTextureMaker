#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/ui/TextInput.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>
#include <fstream>
#include <iomanip>
#include <string>
#include <system_error>
#include <vector>

using namespace geode::prelude;

namespace {
    constexpr int LAYER_Z_BASE = 10;

    enum class LayerKind : int {
        Image = 0,
        Shape = 1,
        Text = 2
    };

    struct TextureLayer {
        std::string name = "Layer";
        std::string imagePath;
        std::string text = "TEXT";
        LayerKind kind = LayerKind::Shape;
        int shape = 0;
        int group = 0;

        float x = 0.f;
        float y = 0.f;
        float scaleX = 1.f;
        float scaleY = 1.f;
        float rotation = 0.f;
        float opacity = 1.f;
        float outline = 3.f;

        GLubyte red = 220;
        GLubyte green = 80;
        GLubyte blue = 255;
        GLubyte outlineRed = 245;
        GLubyte outlineGreen = 235;
        GLubyte outlineBlue = 255;

        bool visible = true;
        bool locked = false;
        bool innerOutline = true;
        bool outerOutline = false;
        bool flipX = false;
        bool flipY = false;

        CCNode* node = nullptr;
    };

    struct EditorState {
        std::vector<TextureLayer> layers;
        int selected = 0;
        int backgroundIndex = 0;
        bool transparent = false;
        bool grid = true;
        bool snap = false;
        bool guides = true;
        float canvasSize = 220.f;
        float zoom = 0.8f;
        float panX = 0.f;
        float panY = 0.f;
    };
}


class CanvasTouchLayer : public CCLayer {
public:
    std::function<bool(CCPoint)> onBegin;
    std::function<void(CCPoint, CCPoint)> onMove;
    std::function<void()> onEnd;

    static CanvasTouchLayer* create() {
        auto ret = new CanvasTouchLayer();
        if (ret && ret->init()) {
            ret->autorelease();
            return ret;
        }
        CC_SAFE_DELETE(ret);
        return nullptr;
    }

    bool init() override {
        if (!CCLayer::init()) return false;
        setTouchEnabled(true);
        setTouchMode(kCCTouchesOneByOne);
        setTouchPriority(-120);
        return true;
    }

    bool ccTouchBegan(CCTouch* touch, CCEvent* event) override {
        return onBegin ? onBegin(touch->getLocation()) : false;
    }

    void ccTouchMoved(CCTouch* touch, CCEvent* event) override {
        if (onMove) onMove(touch->getPreviousLocation(), touch->getLocation());
    }

    void ccTouchEnded(CCTouch* touch, CCEvent* event) override {
        if (onEnd) onEnd();
    }

    void ccTouchCancelled(CCTouch* touch, CCEvent* event) override {
        if (onEnd) onEnd();
    }
};

class TextureMakerPopup : public Popup {
protected:
    std::vector<TextureLayer> m_layers;
    std::vector<EditorState> m_undo;
    std::vector<EditorState> m_redo;
    std::vector<int> m_multiSelected;

    TextureLayer m_clipboard;
    bool m_hasClipboard = false;
    bool m_multiSelectMode = false;

    int m_selectedLayer = 0;
    int m_layerListOffset = 0;
    int m_layerSerial = 0;
    int m_groupSerial = 0;
    int m_backgroundIndex = 0;
    int m_colorIndex = 0;

    bool m_transparentBackground = false;
    bool m_gridEnabled = true;
    bool m_snapToGrid = false;
    bool m_centerGuides = true;
    float m_canvasSize = 220.f;

    float m_zoom = 0.8f;
    float m_panX = 0.f;
    float m_panY = 0.f;

    CCNode* m_canvas = nullptr;
    CCNode* m_layerList = nullptr;
    TextInput* m_editInput = nullptr;
    bool m_draggingCanvas = false;
    std::vector<int> m_draggingLayers;

    const std::vector<ccColor4F> m_palette = {
        ccc4f(0.86f, 0.31f, 1.00f, 1.f),
        ccc4f(0.20f, 0.55f, 1.00f, 1.f),
        ccc4f(1.00f, 0.25f, 0.32f, 1.f),
        ccc4f(0.18f, 0.90f, 0.48f, 1.f),
        ccc4f(1.00f, 0.78f, 0.18f, 1.f),
        ccc4f(1.00f, 0.42f, 0.72f, 1.f),
        ccc4f(0.18f, 0.92f, 0.93f, 1.f),
        ccc4f(0.94f, 0.94f, 0.98f, 1.f),
        ccc4f(0.10f, 0.09f, 0.15f, 1.f)
    };

    const std::vector<std::string> m_shapeNames = {
        "Circle", "Square", "Rounded Square", "Triangle", "Pentagon", "Hexagon", "Star"
    };

    static float clamp01(float value) {
        return std::max(0.f, std::min(1.f, value));
    }

    static float snapValue(float value) {
        return std::round(value / 20.f) * 20.f;
    }

    // Geode's getSaveDir() returns asp::fs::Path, not std::filesystem::path.
    // Convert it explicitly at the boundary so this works on Windows and Android.
    std::filesystem::path projectPath() const {
        const std::filesystem::path saveDir(Mod::get()->getSaveDir().string());
        return saveDir / "noctaly-project.ntm";
    }

    std::filesystem::path exportPath() const {
        const std::filesystem::path saveDir(Mod::get()->getSaveDir().string());
        return saveDir / "exports";
    }

    std::filesystem::path keepProjectAsset(const std::filesystem::path& source) {
        std::error_code ec;
        const std::filesystem::path saveDir(Mod::get()->getSaveDir().string());
        const auto assetDir = saveDir / "assets";
        std::filesystem::create_directories(assetDir, ec);
        if (ec) return source;

        const std::string base = source.stem().string().empty() ? "image" : source.stem().string();
        const std::string extension = source.extension().string();
        for (int suffix = 1; suffix < 10000; ++suffix) {
            const auto target = assetDir / (base + "-" + std::to_string(suffix) + extension);
            if (std::filesystem::exists(target, ec)) continue;
            ec.clear();
            std::filesystem::copy_file(source, target, std::filesystem::copy_options::none, ec);
            if (!ec) return target;
            break;
        }
        // Keep the original path if the file cannot be copied; import can still work this session.
        return source;
    }

    std::vector<CCPoint> createShapePoints(int shape, float radius = 42.f) const {
        std::vector<CCPoint> points;
        const float pi = 3.14159265358979323846f;

        if (shape == 0) {
            for (int i = 0; i < 48; ++i) {
                const float angle = 2.f * pi * static_cast<float>(i) / 48.f;
                points.push_back({ std::cos(angle) * radius, std::sin(angle) * radius });
            }
            return points;
        }

        if (shape == 2) {
            const float corner = 14.f;
            const float half = radius;
            const CCPoint centers[] = {
                { half - corner, half - corner },
                { -half + corner, half - corner },
                { -half + corner, -half + corner },
                { half - corner, -half + corner }
            };
            for (int cornerIndex = 0; cornerIndex < 4; ++cornerIndex) {
                for (int step = 0; step <= 6; ++step) {
                    const float angle = (static_cast<float>(step) / 6.f) * (pi / 2.f)
                        + cornerIndex * (pi / 2.f);
                    points.push_back({
                        centers[cornerIndex].x + std::cos(angle) * corner,
                        centers[cornerIndex].y + std::sin(angle) * corner
                    });
                }
            }
            return points;
        }

        int count = 4;
        if (shape == 3) count = 3;
        if (shape == 4) count = 5;
        if (shape == 5) count = 6;
        if (shape == 6) count = 10;

        for (int i = 0; i < count; ++i) {
            const float angle = -pi / 2.f + (2.f * pi * static_cast<float>(i) / count);
            float r = radius;
            if (shape == 6 && i % 2 == 1) r *= 0.43f;
            points.push_back({ std::cos(angle) * r, std::sin(angle) * r });
        }
        return points;
    }

    CCNode* createNodeForLayer(TextureLayer& layer) {
        CCNode* node = nullptr;

        if (layer.kind == LayerKind::Image) {
            if (layer.imagePath.empty()) return nullptr;
            auto sprite = CCSprite::create(layer.imagePath.c_str());
            if (!sprite) return nullptr;
            sprite->setColor(ccc3(layer.red, layer.green, layer.blue));
            sprite->setOpacity(static_cast<GLubyte>(clamp01(layer.opacity) * 255.f));
            sprite->setFlipX(layer.flipX);
            sprite->setFlipY(layer.flipY);
            node = sprite;
        }
        else if (layer.kind == LayerKind::Text) {
            const char* value = layer.text.empty() ? "TEXT" : layer.text.c_str();
            auto label = CCLabelBMFont::create(value, "bigFont.fnt");
            if (!label) return nullptr;
            label->setColor(ccc3(layer.red, layer.green, layer.blue));
            label->setOpacity(static_cast<GLubyte>(clamp01(layer.opacity) * 255.f));
            node = label;
        }
        else {
            auto draw = CCDrawNode::create();
            if (!draw) return nullptr;

            auto points = createShapePoints(layer.shape);
            const ccColor4F fill = ccc4f(
                layer.red / 255.f,
                layer.green / 255.f,
                layer.blue / 255.f,
                clamp01(layer.opacity)
            );
            const ccColor4F outline = ccc4f(
                layer.outlineRed / 255.f,
                layer.outlineGreen / 255.f,
                layer.outlineBlue / 255.f,
                clamp01(layer.opacity)
            );

            if (layer.outerOutline && layer.outline > 0.f) {
                auto outer = createShapePoints(layer.shape, 48.f);
                draw->drawPolygon(
                    outer.data(),
                    static_cast<unsigned int>(outer.size()),
                    ccc4f(0.f, 0.f, 0.f, 0.f),
                    layer.outline,
                    outline
                );
            }

            draw->drawPolygon(
                points.data(),
                static_cast<unsigned int>(points.size()),
                fill,
                layer.innerOutline ? layer.outline : 0.f,
                outline
            );
            node = draw;
        }

        if (!node) return nullptr;
        node->setPosition({ layer.x, layer.y });
        node->setRotation(layer.rotation);
        node->setScaleX(layer.scaleX);
        node->setScaleY(layer.scaleY);
        node->setVisible(layer.visible);
        return node;
    }

    std::vector<int> selectedIndices() const {
        if (m_multiSelectMode && !m_multiSelected.empty()) {
            return m_multiSelected;
        }
        if (m_selectedLayer >= 0 && m_selectedLayer < static_cast<int>(m_layers.size())) {
            return { m_selectedLayer };
        }
        return {};
    }

    EditorState captureState() const {
        EditorState state;
        state.layers = m_layers;
        for (auto& layer : state.layers) layer.node = nullptr;
        state.selected = m_selectedLayer;
        state.backgroundIndex = m_backgroundIndex;
        state.transparent = m_transparentBackground;
        state.grid = m_gridEnabled;
        state.snap = m_snapToGrid;
        state.guides = m_centerGuides;
        state.canvasSize = m_canvasSize;
        state.zoom = m_zoom;
        state.panX = m_panX;
        state.panY = m_panY;
        return state;
    }

    void pushUndo() {
        m_undo.push_back(captureState());
        if (m_undo.size() > 40) m_undo.erase(m_undo.begin());
        m_redo.clear();
    }

    void setLayerProperties(TextureLayer& layer) {
        if (!layer.node) return;
        layer.node->setPosition({ layer.x, layer.y });
        layer.node->setRotation(layer.rotation);
        layer.node->setScaleX(layer.scaleX);
        layer.node->setScaleY(layer.scaleY);
        layer.node->setVisible(layer.visible);

        if (layer.kind == LayerKind::Image || layer.kind == LayerKind::Text) {
            auto sprite = static_cast<CCSprite*>(layer.node);
            sprite->setOpacity(static_cast<GLubyte>(clamp01(layer.opacity) * 255.f));
            sprite->setColor(ccc3(layer.red, layer.green, layer.blue));
            if (layer.kind == LayerKind::Image) {
                sprite->setFlipX(layer.flipX);
                sprite->setFlipY(layer.flipY);
            }
        }
    }

    void rebuildCanvas() {
        if (!m_canvas) return;

        for (auto& layer : m_layers) {
            if (layer.node) {
                m_canvas->removeChild(layer.node, true);
                layer.node = nullptr;
            }
        }

        m_canvas->removeChildByTag(9000, true);
        m_canvas->removeChildByTag(9001, true);
        m_canvas->removeChildByTag(9002, true);

        const float canvasHalf = m_canvasSize / 2.f;
        if (!m_transparentBackground) {
            const ccColor4B backgrounds[] = {
                ccc4(35, 25, 52, 255),
                ccc4(245, 245, 250, 255),
                ccc4(45, 48, 58, 255),
                ccc4(255, 232, 205, 255)
            };
            auto background = CCLayerColor::create(
                backgrounds[m_backgroundIndex % 4],
                m_canvasSize,
                m_canvasSize
            );
            background->setPosition({ -canvasHalf, -canvasHalf });
            background->setTag(9000);
            m_canvas->addChild(background, 0);
        }

        if (m_gridEnabled) {
            auto grid = CCDrawNode::create();
            const auto gridColor = ccc4f(0.65f, 0.58f, 0.78f, 0.28f);
            for (float p = -canvasHalf; p <= canvasHalf; p += 20.f) {
                grid->drawSegment({ p, -canvasHalf }, { p, canvasHalf }, 0.5f, gridColor);
                grid->drawSegment({ -canvasHalf, p }, { canvasHalf, p }, 0.5f, gridColor);
            }
            grid->setTag(9001);
            m_canvas->addChild(grid, 1);
        }

        if (m_centerGuides) {
            auto guides = CCDrawNode::create();
            const auto guideColor = ccc4f(0.95f, 0.65f, 1.f, 0.65f);
            guides->drawSegment({ 0.f, -canvasHalf }, { 0.f, canvasHalf }, 1.f, guideColor);
            guides->drawSegment({ -canvasHalf, 0.f }, { canvasHalf, 0.f }, 1.f, guideColor);
            guides->setTag(9002);
            m_canvas->addChild(guides, 2);
        }

        for (int i = 0; i < static_cast<int>(m_layers.size()); ++i) {
            auto& layer = m_layers[i];
            layer.node = createNodeForLayer(layer);
            if (layer.node) m_canvas->addChild(layer.node, LAYER_Z_BASE + i);
        }

        m_canvas->setScale(m_zoom);
        m_canvas->setPosition({ 355.f + m_panX, 220.f + m_panY });
        refreshLayerInfo();
    }

    void restoreState(const EditorState& state) {
        for (auto& layer : m_layers) {
            if (layer.node && m_canvas) m_canvas->removeChild(layer.node, true);
        }
        m_layers = state.layers;
        for (auto& layer : m_layers) layer.node = nullptr;
        m_selectedLayer = state.selected;
        m_layerListOffset = std::max(0, (state.selected / 11) * 11);
        m_backgroundIndex = ((state.backgroundIndex % 4) + 4) % 4;
        m_transparentBackground = state.transparent;
        m_gridEnabled = state.grid;
        m_snapToGrid = state.snap;
        m_centerGuides = state.guides;
        m_canvasSize = std::max(100.f, std::min(600.f, state.canvasSize));
        m_zoom = std::max(0.35f, std::min(2.5f, state.zoom));
        m_panX = state.panX;
        m_panY = state.panY;
        if (m_layers.empty()) m_selectedLayer = 0;
        else m_selectedLayer = std::max(0, std::min(m_selectedLayer, static_cast<int>(m_layers.size()) - 1));
        m_layerListOffset = m_layers.empty() ? 0 : (m_selectedLayer / 11) * 11;
        m_multiSelected.clear();
        rebuildCanvas();
        refreshLayers();
    }

    void applyTransform(float dx, float dy) {
        auto indices = selectedIndices();
        if (indices.empty()) return;
        pushUndo();
        for (int index : indices) {
            auto& layer = m_layers[index];
            if (layer.locked) continue;
            layer.x += dx;
            layer.y += dy;
            if (m_snapToGrid) {
                layer.x = snapValue(layer.x);
                layer.y = snapValue(layer.y);
            }
            setLayerProperties(layer);
        }
        refreshLayerInfo();
        autosave();
    }

    void applyScale(float factor) {
        auto indices = selectedIndices();
        if (indices.empty()) return;
        pushUndo();
        for (int index : indices) {
            auto& layer = m_layers[index];
            if (layer.locked) continue;
            layer.scaleX = std::max(0.05f, std::min(8.f, layer.scaleX * factor));
            layer.scaleY = std::max(0.05f, std::min(8.f, layer.scaleY * factor));
            setLayerProperties(layer);
        }
        refreshLayerInfo();
        autosave();
    }

    void applyRotation(float amount) {
        auto indices = selectedIndices();
        if (indices.empty()) return;
        pushUndo();
        for (int index : indices) {
            auto& layer = m_layers[index];
            if (layer.locked) continue;
            layer.rotation += amount;
            setLayerProperties(layer);
        }
        refreshLayerInfo();
        autosave();
    }

    void applyOpacity(float amount) {
        auto indices = selectedIndices();
        if (indices.empty()) return;
        pushUndo();
        for (int index : indices) {
            auto& layer = m_layers[index];
            if (layer.locked) continue;
            layer.opacity = clamp01(layer.opacity + amount);
        }
        rebuildCanvas();
        refreshLayerInfo();
        autosave();
    }

    void autosave() {
        saveProjectTo(projectPath());
    }

    bool saveProjectTo(const std::filesystem::path& path) {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        std::ofstream out(path);
        if (!out.is_open()) return false;

        out << "NOCTALY_TEXTURE_PROJECT 3\n";
        out << m_backgroundIndex << ' '
            << m_transparentBackground << ' '
            << m_gridEnabled << ' '
            << m_snapToGrid << ' '
            << m_centerGuides << ' '
            << m_canvasSize << ' '
            << m_zoom << ' ' << m_panX << ' ' << m_panY << '\n';
        out << m_layers.size() << '\n';

        for (const auto& layer : m_layers) {
            out << std::quoted(layer.name) << ' '
                << std::quoted(layer.imagePath) << ' '
                << std::quoted(layer.text) << ' '
                << static_cast<int>(layer.kind) << ' '
                << layer.shape << ' ' << layer.group << ' '
                << layer.x << ' ' << layer.y << ' '
                << layer.scaleX << ' ' << layer.scaleY << ' '
                << layer.rotation << ' ' << layer.opacity << ' ' << layer.outline << ' '
                << static_cast<int>(layer.red) << ' '
                << static_cast<int>(layer.green) << ' '
                << static_cast<int>(layer.blue) << ' '
                << static_cast<int>(layer.outlineRed) << ' '
                << static_cast<int>(layer.outlineGreen) << ' '
                << static_cast<int>(layer.outlineBlue) << ' '
                << layer.visible << ' ' << layer.locked << ' '
                << layer.innerOutline << ' ' << layer.outerOutline << ' '
                << layer.flipX << ' ' << layer.flipY << '\n';
        }
        return static_cast<bool>(out);
    }

    bool loadProjectFrom(const std::filesystem::path& path) {
        std::ifstream in(path);
        if (!in.is_open()) return false;

        std::string header;
        std::getline(in, header);
        if (header != "NOCTALY_TEXTURE_PROJECT 3") return false;

        EditorState state;
        in >> state.backgroundIndex
           >> state.transparent
           >> state.grid
           >> state.snap
           >> state.guides
           >> state.canvasSize
           >> state.zoom >> state.panX >> state.panY;

        std::size_t count = 0;
        in >> count;
        if (!in.good() || count > 500) return false;

        state.layers.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            TextureLayer layer;
            int kind = 0;
            int r = 255, g = 255, b = 255;
            int orr = 255, org = 255, orb = 255;

            in >> std::quoted(layer.name)
               >> std::quoted(layer.imagePath)
               >> std::quoted(layer.text)
               >> kind
               >> layer.shape >> layer.group
               >> layer.x >> layer.y
               >> layer.scaleX >> layer.scaleY
               >> layer.rotation >> layer.opacity >> layer.outline
               >> r >> g >> b >> orr >> org >> orb
               >> layer.visible >> layer.locked
               >> layer.innerOutline >> layer.outerOutline
               >> layer.flipX >> layer.flipY;
            if (!in.good()) return false;

            if (kind < 0 || kind > 2) kind = 1;
            layer.kind = static_cast<LayerKind>(kind);
            layer.shape = std::max(0, std::min(6, layer.shape));
            layer.scaleX = std::max(0.05f, std::min(8.f, layer.scaleX));
            layer.scaleY = std::max(0.05f, std::min(8.f, layer.scaleY));
            layer.opacity = clamp01(layer.opacity);
            layer.red = static_cast<GLubyte>(std::max(0, std::min(255, r)));
            layer.green = static_cast<GLubyte>(std::max(0, std::min(255, g)));
            layer.blue = static_cast<GLubyte>(std::max(0, std::min(255, b)));
            layer.outlineRed = static_cast<GLubyte>(std::max(0, std::min(255, orr)));
            layer.outlineGreen = static_cast<GLubyte>(std::max(0, std::min(255, org)));
            layer.outlineBlue = static_cast<GLubyte>(std::max(0, std::min(255, orb)));
            layer.node = nullptr;
            state.layers.push_back(layer);
        }

        restoreState(state);
        autosave();
        return true;
    }

    bool handleCanvasTouchBegin(CCPoint worldPoint) {
        const CCPoint mainPoint = m_mainLayer->convertToNodeSpace(worldPoint);
        if (m_editInput && m_editInput->boundingBox().containsPoint(mainPoint)) return false;

        const CCPoint local = m_canvas->convertToNodeSpace(worldPoint);
        const float half = m_canvasSize / 2.f;
        if (local.x < -half || local.x > half || local.y < -half || local.y > half) {
            return false;
        }

        m_draggingLayers.clear();
        m_draggingCanvas = true;
        for (int i = static_cast<int>(m_layers.size()) - 1; i >= 0; --i) {
            const auto& layer = m_layers[i];
            if (!layer.visible || !layer.node || !layer.node->boundingBox().containsPoint(local)) continue;
            if (layer.locked) break;

            m_selectedLayer = i;
            if (m_multiSelectMode) {
                if (std::find(m_multiSelected.begin(), m_multiSelected.end(), i) == m_multiSelected.end()) {
                    m_multiSelected.push_back(i);
                }
                m_draggingLayers = selectedIndices();
            }
            else {
                m_multiSelected.clear();
                m_draggingLayers.push_back(i);
            }
            m_draggingCanvas = false;
            break;
        }

        pushUndo();
        refreshLayers();
        return true;
    }

    void handleCanvasTouchMove(CCPoint previousWorld, CCPoint currentWorld) {
        if (m_draggingCanvas) {
            m_panX += currentWorld.x - previousWorld.x;
            m_panY += currentWorld.y - previousWorld.y;
            m_canvas->setPosition({ 355.f + m_panX, 220.f + m_panY });
            return;
        }

        const CCPoint previous = m_canvas->convertToNodeSpace(previousWorld);
        const CCPoint current = m_canvas->convertToNodeSpace(currentWorld);
        const float dx = current.x - previous.x;
        const float dy = current.y - previous.y;
        for (int index : m_draggingLayers) {
            if (index < 0 || index >= static_cast<int>(m_layers.size())) continue;
            auto& layer = m_layers[index];
            if (layer.locked) continue;
            layer.x += dx;
            layer.y += dy;
            if (m_snapToGrid) {
                layer.x = snapValue(layer.x);
                layer.y = snapValue(layer.y);
            }
            setLayerProperties(layer);
        }
        refreshLayerInfo();
    }

    void handleCanvasTouchEnd() {
        m_draggingCanvas = false;
        m_draggingLayers.clear();
        refreshLayers();
        autosave();
    }

    void refreshLayerInfo() {
        m_mainLayer->removeChildByTag(3002, true);
        if (m_layers.empty()) return;
        m_selectedLayer = std::max(0, std::min(m_selectedLayer, static_cast<int>(m_layers.size()) - 1));
        const auto& layer = m_layers[m_selectedLayer];

        std::string kind = "Shape";
        if (layer.kind == LayerKind::Image) kind = "Image";
        if (layer.kind == LayerKind::Text) kind = "Text";
        std::string info = kind + " | X " + std::to_string(static_cast<int>(layer.x))
            + " Y " + std::to_string(static_cast<int>(layer.y))
            + " | " + std::to_string(static_cast<int>(layer.opacity * 100.f)) + "%"
            + (layer.locked ? " | LOCKED" : "");

        auto label = CCLabelBMFont::create(info.c_str(), "chatFont.fnt");
        label->setScale(0.31f);
        label->setPosition({ 355.f, 92.f });
        label->setTag(3002);
        m_mainLayer->addChild(label);
    }

    void refreshLayers() {
        if (m_layerList) {
            m_mainLayer->removeChild(m_layerList, true);
            m_layerList = nullptr;
        }

        m_layerList = CCNode::create();
        m_layerList->setTag(2001);

        auto title = CCLabelBMFont::create("LAYERS", "goldFont.fnt");
        title->setScale(0.42f);
        title->setPosition({ 78.f, 286.f });
        m_layerList->addChild(title);

        auto listMenu = CCMenu::create();
        listMenu->setPosition({ 0.f, 0.f });
        const int maxVisible = 11;
        for (int row = 0; row < maxVisible; ++row) {
            const int i = m_layerListOffset + row;
            if (i >= static_cast<int>(m_layers.size())) break;
            const auto& layer = m_layers[i];
            const bool selected = (i == m_selectedLayer);
            std::string marker = selected ? "> " : "  ";
            if (m_multiSelectMode && std::find(m_multiSelected.begin(), m_multiSelected.end(), i) != m_multiSelected.end()) {
                marker = "* ";
            }
            std::string suffix = layer.visible ? "" : " [H]";
            if (layer.locked) suffix += " [L]";
            std::string text = marker + layer.name + suffix;
            auto rowNode = CCNode::create();
            rowNode->setContentSize({ 132.f, 16.f });
            std::vector<CCPoint> rowCorners;
            constexpr float rowW = 132.f;
            constexpr float rowH = 16.f;
            constexpr float rowR = 4.f;
            const CCPoint rowCenters[] = {
                { rowW - rowR, rowH - rowR }, { rowR, rowH - rowR },
                { rowR, rowR }, { rowW - rowR, rowR }
            };
            const float rowStarts[] = { 0.f, 90.f, 180.f, 270.f };
            for (int corner = 0; corner < 4; ++corner) {
                for (int step = 0; step <= 3; ++step) {
                    const float angle = (rowStarts[corner] + 90.f * step / 3.f)
                        * 3.1415926535f / 180.f;
                    rowCorners.push_back({
                        rowCenters[corner].x + rowR * std::cos(angle),
                        rowCenters[corner].y + rowR * std::sin(angle)
                    });
                }
            }
            auto rowBg = CCDrawNode::create();
            rowBg->drawPolygon(
                rowCorners.data(), static_cast<unsigned int>(rowCorners.size()),
                selected ? ccc4f(0.85f, 0.39f, 0.75f, 0.96f) : ccc4f(0.69f, 0.28f, 0.59f, 0.88f),
                1.5f, ccc4f(1.f, 0.30f, 0.80f, 1.f)
            );
            rowNode->addChild(rowBg, -1);
            auto label = CCLabelBMFont::create(text.c_str(), "chatFont.fnt");
            label->setScale(0.29f);
            label->setAnchorPoint({ 0.f, 0.5f });
            label->setPosition({ 5.f, 8.f });
            rowNode->addChild(label);
            auto item = CCMenuItemSpriteExtra::create(rowNode, this, menu_selector(TextureMakerPopup::onSelectLayer));
            item->setTag(i);
            item->setAnchorPoint({ 0.f, 0.5f });
            item->setPosition({ 18.f, 263.f - (i * 17.f) });
            listMenu->addChild(item);
        }
        m_layerList->addChild(listMenu);
        m_mainLayer->addChild(m_layerList);
        refreshLayerInfo();
    }

    void showMessage(const char* title, const std::string& message) {
        FLAlertLayer::create(title, message, "OK")->show();
    }

    void onShowGuide(CCObject*) {
        showMessage(
            "Quick Guide",
            "NEW: Start a project. SHAPE / TEXT: Add content. IMPORT: Add an image.\n\n"
            "Tap a layer name to select it. UP / DOWN changes its order.\n"
            "DUPLICATE, COPY, PASTE, RENAME, LOCK and DELETE manage layers.\n\n"
            "X / Y moves the selected layer. SCALE and ROTATE change it.\n"
            "OPACITY and R / G / B adjust its appearance. OUTLINE changes border thickness.\n\n"
            "SIZE changes the canvas. ZOOM and PAN move the view. GRID, SNAP and GUIDES help align objects.\n"
            "SAVE stores your project. LOAD opens it again. EXPORT creates a PNG.\n\n"
            "Select a layer before using layer-editing buttons. Use UNDO / REDO to reverse changes."
        );
    }

    const char* editorButtonIcon(const std::string& text) const {
        // Keep icons to ASCII glyphs supported by Geometry Dash's bundled BMFont.
        // These compact pictograms render consistently on Android and desktop.
        if (text == "New") return "+";
        if (text == "Shape" || text == "Shape Next") return "O";
        if (text == "Text" || text == "Edit Text") return "T";
        if (text == "Import" || text == "Paste") return "V";
        if (text == "Save") return "S";
        if (text == "Load") return "L";
        if (text == "Export" || text == "Layer PNG") return "E";
        if (text == "Duplicate") return "D";
        if (text == "Copy") return "C";
        if (text == "Rename") return "R";
        if (text == "Lock") return "K";
        if (text == "Group" || text == "Ungroup") return "G";
        if (text == "Multi") return "M";
        if (text == "List-") return "<";
        if (text == "List+") return ">";
        if (text == "Replace") return "R";
        if (text == "Merge") return "M";
        if (text == "Up" || text == "Pan U" || text == "Y+") return "^";
        if (text == "Down" || text == "Pan D" || text == "Y-") return "v";
        if (text == "Show/Hide") return "H";
        if (text == "Delete") return "X";
        if (text == "Undo") return "U";
        if (text == "Redo") return "R";
        if (text == "Tint" || text == "BG") return "C";
        if (text == "X-" || text == "Pan L") return "<";
        if (text == "X+" || text == "Pan R") return ">";
        if (text == "Center" || text == "Reset View") return "O";
        if (text == "Scale-") return "-";
        if (text == "Scale+") return "+";
        if (text == "Rotate-") return "<";
        if (text == "Rotate+") return ">";
        if (text == "Opacity-") return "-";
        if (text == "Opacity+") return "+";
        if (text == "R-") return "r-";
        if (text == "R+") return "r+";
        if (text == "G-") return "g-";
        if (text == "G+") return "g+";
        if (text == "B-") return "b-";
        if (text == "B+") return "b+";
        if (text == "Outline-") return "-";
        if (text == "Outline+") return "+";
        if (text == "Size-") return "-";
        if (text == "Size+") return "+";
        if (text == "Zoom-") return "-";
        if (text == "Zoom+") return "+";
        if (text == "Grid") return "#";
        if (text == "Snap") return "S";
        if (text == "Guides") return "+";
        if (text == "Transparent") return "T";
        if (text == "Inner") return "I";
        if (text == "Outer") return "O";
        if (text == "Flip X") return "X";
        if (text == "Flip Y") return "Y";
        return "*";
    }

    void addEditorButton(CCMenu* menu, const char* text, SEL_MenuHandler callback, float x, float y, float scale = 0.26f) {
        auto content = CCNode::create();
        content->setContentSize({ 54.f, 30.f });
        content->setAnchorPoint({ 0.5f, 0.5f });

        // Rounded-square button matching the supplied reference: darker pink
        // fill with a bright pink outline. Draw sampled corner arcs so the
        // shape stays consistent on desktop and Android.
        std::vector<CCPoint> rounded;
        constexpr float w = 54.f;
        constexpr float h = 30.f;
        constexpr float r = 7.f;
        constexpr int cornerSteps = 5;
        const CCPoint centers[] = {
            { w - r, h - r }, { r, h - r }, { r, r }, { w - r, r }
        };
        const float starts[] = { 0.f, 90.f, 180.f, 270.f };
        for (int corner = 0; corner < 4; ++corner) {
            for (int step = 0; step <= cornerSteps; ++step) {
                const float angle = (starts[corner] + 90.f * step / cornerSteps)
                    * 3.1415926535f / 180.f;
                rounded.push_back({
                    centers[corner].x + r * std::cos(angle),
                    centers[corner].y + r * std::sin(angle)
                });
            }
        }
        auto buttonShape = CCDrawNode::create();
        buttonShape->drawPolygon(
            rounded.data(), static_cast<unsigned int>(rounded.size()),
            ccc4f(0.69f, 0.28f, 0.59f, 1.f), 2.5f,
            ccc4f(1.f, 0.30f, 0.80f, 1.f)
        );
        content->addChild(buttonShape);

        // Use a clear text-only label instead of the tiny icon + caption.
        // Short labels (such as "Down") are larger; longer labels shrink just
        // enough to remain inside the button.
        auto caption = CCLabelBMFont::create(text, "chatFont.fnt");
        const auto labelLength = std::string(text).size();
        float textScale = 0.34f;
        if (labelLength > 8) textScale = 0.20f;
        else if (labelLength > 6) textScale = 0.23f;
        else if (labelLength > 4) textScale = 0.28f;
        caption->setScale(textScale);
        caption->setPosition({ 27.f, 15.f });
        content->addChild(caption);

        auto button = CCMenuItemSpriteExtra::create(content, this, callback);
        button->setPosition({ x, y });
        menu->addChild(button);
    }

    void onLayerListPrevious(CCObject*) {
        m_layerListOffset = std::max(0, m_layerListOffset - 11);
        refreshLayers();
    }

    void onLayerListNext(CCObject*) {
        const int maxOffset = m_layers.empty() ? 0 : ((static_cast<int>(m_layers.size()) - 1) / 11) * 11;
        m_layerListOffset = std::min(maxOffset, m_layerListOffset + 11);
        refreshLayers();
    }

    void onSelectLayer(CCObject* sender) {
        const int index = sender->getTag();
        if (index < 0 || index >= static_cast<int>(m_layers.size())) return;

        m_selectedLayer = index;
        if (index < m_layerListOffset || index >= m_layerListOffset + 11) {
            m_layerListOffset = (index / 11) * 11;
        }
        if (m_multiSelectMode) {
            auto found = std::find(m_multiSelected.begin(), m_multiSelected.end(), index);
            if (found == m_multiSelected.end()) m_multiSelected.push_back(index);
            else m_multiSelected.erase(found);
        }
        else {
            m_multiSelected.clear();
        }
        refreshLayers();
    }

    void onAddShape(CCObject*) {
        pushUndo();
        TextureLayer layer;
        layer.name = "Shape " + std::to_string(++m_layerSerial);
        layer.kind = LayerKind::Shape;
        layer.shape = m_colorIndex % static_cast<int>(m_shapeNames.size());
        const auto color = m_palette[m_colorIndex % m_palette.size()];
        layer.red = static_cast<GLubyte>(color.r * 255.f);
        layer.green = static_cast<GLubyte>(color.g * 255.f);
        layer.blue = static_cast<GLubyte>(color.b * 255.f);
        layer.node = nullptr;
        m_layers.push_back(layer);
        m_selectedLayer = static_cast<int>(m_layers.size()) - 1;
        m_layerListOffset = (m_selectedLayer / 11) * 11;
        rebuildCanvas();
        refreshLayers();
        autosave();
    }

    void onAddText(CCObject*) {
        pushUndo();
        TextureLayer layer;
        layer.name = "Text " + std::to_string(++m_layerSerial);
        layer.kind = LayerKind::Text;
        layer.text = "TEXT";
        layer.scaleX = 0.6f;
        layer.scaleY = 0.6f;
        layer.node = nullptr;
        m_layers.push_back(layer);
        m_selectedLayer = static_cast<int>(m_layers.size()) - 1;
        m_layerListOffset = (m_selectedLayer / 11) * 11;
        rebuildCanvas();
        refreshLayers();
        autosave();
    }

    void onImportImage(CCObject*) {
        geode::utils::file::FilePickOptions options;
        options.filters.push_back({ "Images", { "png", "jpg", "jpeg", "webp" } });

        this->retain();
        geode::async::spawn(
            geode::utils::file::pick(geode::utils::file::PickMode::OpenFile, options),
            [this](geode::utils::file::PickResult result) {
                if (result.isOk()) {
                    auto selected = result.unwrap();
                    if (selected.has_value()) {
                        const auto sourcePath = selected.value();
                        const auto path = keepProjectAsset(std::filesystem::path(sourcePath.string()));
                        auto sprite = CCSprite::create(path.string().c_str());
                        if (sprite) {
                            pushUndo();
                            TextureLayer layer;
                            layer.name = path.stem().string();
                            if (layer.name.empty()) layer.name = "Image";
                            layer.kind = LayerKind::Image;
                            layer.imagePath = path.string();
                            // Imported images start untinted; users can apply tint afterward.
                            layer.red = layer.green = layer.blue = 255;
                            const float width = sprite->getContentSize().width;
                            const float height = sprite->getContentSize().height;
                            if (width > 0.f && height > 0.f) {
                                layer.scaleX = std::min(82.f / width, 82.f / height);
                                layer.scaleY = layer.scaleX;
                            }
                            layer.node = nullptr;
                            m_layers.push_back(layer);
                            m_selectedLayer = static_cast<int>(m_layers.size()) - 1;
                            m_layerListOffset = (m_selectedLayer / 11) * 11;
                            rebuildCanvas();
                            refreshLayers();
                            autosave();
                        }
                        else {
                            showMessage("Import Failed", "The image could not be decoded by the game engine.");
                        }
                    }
                }
                else {
                    showMessage("Import Failed", "The image picker returned an error.");
                }
                this->release();
            }
        );
    }

    void onReplaceImage(CCObject*) {
        if (m_layers.empty() || m_layers[m_selectedLayer].kind != LayerKind::Image) {
            showMessage("Replace Image", "Select an image layer first.");
            return;
        }

        const int targetIndex = m_selectedLayer;
        geode::utils::file::FilePickOptions options;
        options.filters.push_back({ "Images", { "png", "jpg", "jpeg", "webp" } });

        this->retain();
        geode::async::spawn(
            geode::utils::file::pick(geode::utils::file::PickMode::OpenFile, options),
            [this, targetIndex](geode::utils::file::PickResult result) {
                if (result.isOk()) {
                    auto selected = result.unwrap();
                    if (selected.has_value() && targetIndex >= 0 && targetIndex < static_cast<int>(m_layers.size())) {
                        const auto sourcePath = selected.value();
                        const auto path = keepProjectAsset(std::filesystem::path(sourcePath.string()));
                        auto testSprite = CCSprite::create(path.string().c_str());
                        if (testSprite) {
                            pushUndo();
                            // Only the source image changes; transform, opacity, tint and layer order remain intact.
                            m_layers[targetIndex].imagePath = path.string();
                            rebuildCanvas();
                            refreshLayers();
                            autosave();
                        }
                        else {
                            showMessage("Replace Failed", "The selected file could not be decoded.");
                        }
                    }
                }
                else {
                    showMessage("Replace Failed", "The image picker returned an error.");
                }
                this->release();
            }
        );
    }

    void onDuplicateLayer(CCObject*) {
        if (m_layers.empty()) return;
        pushUndo();
        TextureLayer copy = m_layers[m_selectedLayer];
        copy.node = nullptr;
        copy.name += " Copy";
        copy.x += 10.f;
        copy.y -= 10.f;
        m_layers.push_back(copy);
        m_selectedLayer = static_cast<int>(m_layers.size()) - 1;
        m_layerListOffset = (m_selectedLayer / 11) * 11;
        m_multiSelected.clear();
        rebuildCanvas();
        refreshLayers();
        autosave();
    }

    void onCopyLayer(CCObject*) {
        if (m_layers.empty()) return;
        m_clipboard = m_layers[m_selectedLayer];
        m_clipboard.node = nullptr;
        m_hasClipboard = true;
        showMessage("Copied", "Selected layer copied.");
    }

    void onPasteLayer(CCObject*) {
        if (!m_hasClipboard) return;
        pushUndo();
        TextureLayer copy = m_clipboard;
        copy.node = nullptr;
        copy.name += " Copy";
        copy.x += 12.f;
        copy.y -= 12.f;
        m_layers.push_back(copy);
        m_selectedLayer = static_cast<int>(m_layers.size()) - 1;
        m_layerListOffset = (m_selectedLayer / 11) * 11;
        rebuildCanvas();
        refreshLayers();
        autosave();
    }

    void openLayerInput(bool editText) {
        if (m_layers.empty()) return;
        if (editText && m_layers[m_selectedLayer].kind != LayerKind::Text) {
            showMessage("Edit Text", "Select a text layer first.");
            return;
        }
        if (m_editInput) {
            m_mainLayer->removeChild(m_editInput, true);
            m_editInput = nullptr;
        }

        auto input = TextInput::create(190.f, editText ? "Enter text" : "Enter layer name");
        if (!input) return;
        input->setScale(0.72f);
        input->setMaxCharCount(editText ? 80 : 32);
        input->setCommonFilter(editText ? CommonFilter::Text : CommonFilter::Name);
        input->setLabel(editText ? "TEXT CONTENT" : "LAYER NAME");
        input->setString(editText ? m_layers[m_selectedLayer].text : m_layers[m_selectedLayer].name);
        input->setPosition({ 280.f, 265.f });
        input->setEnterCallback([this, editText](std::string const& value) {
            if (!value.empty() && m_selectedLayer >= 0 && m_selectedLayer < static_cast<int>(m_layers.size())) {
                pushUndo();
                if (editText) m_layers[m_selectedLayer].text = value;
                else m_layers[m_selectedLayer].name = value;
                rebuildCanvas();
                refreshLayers();
                autosave();
            }
            if (m_editInput) {
                m_mainLayer->removeChild(m_editInput, true);
                m_editInput = nullptr;
            }
        });
        m_editInput = input;
        m_mainLayer->addChild(input, 1000);
        input->focus();
    }

    void onRenameLayer(CCObject*) { openLayerInput(false); }
    void onEditText(CCObject*) { openLayerInput(true); }

    void onToggleLock(CCObject*) {
        if (m_layers.empty()) return;
        pushUndo();
        auto indices = selectedIndices();
        for (int index : indices) m_layers[index].locked = !m_layers[index].locked;
        refreshLayers();
        autosave();
    }

    void onToggleVisibility(CCObject*) {
        if (m_layers.empty()) return;
        pushUndo();
        auto indices = selectedIndices();
        for (int index : indices) {
            auto& layer = m_layers[index];
            layer.visible = !layer.visible;
            if (layer.node) layer.node->setVisible(layer.visible);
        }
        refreshLayers();
        autosave();
    }

    void onDeleteLayer(CCObject*) {
        if (m_layers.empty()) return;
        pushUndo();
        auto indices = selectedIndices();
        std::sort(indices.begin(), indices.end(), std::greater<int>());
        for (int index : indices) {
            if (index < 0 || index >= static_cast<int>(m_layers.size())) continue;
            if (m_layers[index].locked) continue;
            if (m_layers[index].node && m_canvas) m_canvas->removeChild(m_layers[index].node, true);
            m_layers.erase(m_layers.begin() + index);
        }
        m_multiSelected.clear();
        if (m_layers.empty()) m_selectedLayer = 0;
        else m_selectedLayer = std::max(0, std::min(m_selectedLayer, static_cast<int>(m_layers.size()) - 1));
        m_layerListOffset = m_layers.empty() ? 0 : std::min(m_layerListOffset, ((static_cast<int>(m_layers.size()) - 1) / 11) * 11);
        rebuildCanvas();
        refreshLayers();
        autosave();
    }

    void onMoveLayerUp(CCObject*) {
        if (m_selectedLayer <= 0 || m_layers.empty()) return;
        pushUndo();
        std::swap(m_layers[m_selectedLayer], m_layers[m_selectedLayer - 1]);
        --m_selectedLayer;
        m_layerListOffset = (m_selectedLayer / 11) * 11;
        m_multiSelected.clear();
        rebuildCanvas();
        refreshLayers();
        autosave();
    }

    void onMoveLayerDown(CCObject*) {
        if (m_selectedLayer < 0 || m_selectedLayer >= static_cast<int>(m_layers.size()) - 1) return;
        pushUndo();
        std::swap(m_layers[m_selectedLayer], m_layers[m_selectedLayer + 1]);
        ++m_selectedLayer;
        m_layerListOffset = (m_selectedLayer / 11) * 11;
        m_multiSelected.clear();
        rebuildCanvas();
        refreshLayers();
        autosave();
    }

    void onToggleMultiSelect(CCObject*) {
        m_multiSelectMode = !m_multiSelectMode;
        m_multiSelected.clear();
        if (m_multiSelectMode && !m_layers.empty()) m_multiSelected.push_back(m_selectedLayer);
        refreshLayers();
        showMessage("Multi-select", m_multiSelectMode ? "Tap layer names to add or remove them from the selection." : "Multi-select is off.");
    }

    void onGroupLayers(CCObject*) {
        auto indices = selectedIndices();
        if (indices.size() < 2) {
            showMessage("Group Layers", "Select at least two layers while Multi-select is enabled.");
            return;
        }
        pushUndo();
        const int group = ++m_groupSerial;
        for (int index : indices) m_layers[index].group = group;
        refreshLayers();
        autosave();
    }

    void onUngroupLayers(CCObject*) {
        auto indices = selectedIndices();
        if (indices.empty()) return;
        pushUndo();
        for (int index : indices) m_layers[index].group = 0;
        refreshLayers();
        autosave();
    }

    void onMergeLayers(CCObject*) {
        auto selected = selectedIndices();
        std::vector<int> mergeIndices;
        for (int index : selected) {
            if (index >= 0 && index < static_cast<int>(m_layers.size()) &&
                m_layers[index].visible && !m_layers[index].locked) {
                mergeIndices.push_back(index);
            }
        }
        if (mergeIndices.size() < 2) {
            showMessage("Merge Layers", "Select at least two visible, unlocked layers in Multi-select mode.");
            return;
        }

        std::filesystem::path mergedPath;
        std::error_code pathError;
        do {
            mergedPath = exportPath() / ("merged-layer-" + std::to_string(++m_layerSerial) + ".png");
        } while (std::filesystem::exists(mergedPath, pathError));
        if (!exportLayers(mergeIndices, mergedPath, false)) {
            showMessage("Merge Failed", "Could not render the selected layers.");
            return;
        }

        pushUndo();
        std::sort(mergeIndices.begin(), mergeIndices.end(), std::greater<int>());
        for (int index : mergeIndices) {
            if (m_layers[index].node && m_canvas) m_canvas->removeChild(m_layers[index].node, true);
            m_layers.erase(m_layers.begin() + index);
        }

        TextureLayer merged;
        merged.name = "Merged Layer " + std::to_string(m_layerSerial);
        merged.kind = LayerKind::Image;
        merged.imagePath = mergedPath.string();
        merged.red = merged.green = merged.blue = 255;
        merged.scaleX = merged.scaleY = 1.f;
        m_layers.push_back(merged);
        m_selectedLayer = static_cast<int>(m_layers.size()) - 1;
        m_layerListOffset = (m_selectedLayer / 11) * 11;
        m_multiSelected.clear();
        rebuildCanvas();
        refreshLayers();
        autosave();
    }

    void onRotateLeft(CCObject*) { applyRotation(-15.f); }
    void onRotateRight(CCObject*) { applyRotation(15.f); }
    void onScaleDown(CCObject*) { applyScale(0.9f); }
    void onScaleUp(CCObject*) { applyScale(1.1f); }
    void onOpacityDown(CCObject*) { applyOpacity(-0.1f); }
    void onOpacityUp(CCObject*) { applyOpacity(0.1f); }

    void onMoveLeft(CCObject*) { applyTransform(-10.f, 0.f); }
    void onMoveRight(CCObject*) { applyTransform(10.f, 0.f); }
    void onMoveUp(CCObject*) { applyTransform(0.f, 10.f); }
    void onMoveDown(CCObject*) { applyTransform(0.f, -10.f); }

    void onCenterLayer(CCObject*) {
        auto indices = selectedIndices();
        if (indices.empty()) return;
        pushUndo();
        for (int index : indices) {
            if (m_layers[index].locked) continue;
            m_layers[index].x = 0.f;
            m_layers[index].y = 0.f;
            setLayerProperties(m_layers[index]);
        }
        refreshLayerInfo();
        autosave();
    }

    void onCanvasSmaller(CCObject*) {
        if (m_canvasSize <= 100.f) return;
        pushUndo();
        m_canvasSize = std::max(100.f, m_canvasSize - 20.f);
        rebuildCanvas();
        autosave();
    }

    void onCanvasLarger(CCObject*) {
        if (m_canvasSize >= 600.f) return;
        pushUndo();
        m_canvasSize = std::min(600.f, m_canvasSize + 20.f);
        rebuildCanvas();
        autosave();
    }

    void onZoomIn(CCObject*) {
        m_zoom = std::min(2.5f, m_zoom * 1.1f);
        m_canvas->setScale(m_zoom);
        autosave();
    }

    void onZoomOut(CCObject*) {
        m_zoom = std::max(0.35f, m_zoom / 1.1f);
        m_canvas->setScale(m_zoom);
        autosave();
    }

    void onPanLeft(CCObject*) { m_panX -= 10.f; m_canvas->setPosition({ 355.f + m_panX, 220.f + m_panY }); autosave(); }
    void onPanRight(CCObject*) { m_panX += 10.f; m_canvas->setPosition({ 355.f + m_panX, 220.f + m_panY }); autosave(); }
    void onPanUp(CCObject*) { m_panY += 10.f; m_canvas->setPosition({ 355.f + m_panX, 220.f + m_panY }); autosave(); }
    void onPanDown(CCObject*) { m_panY -= 10.f; m_canvas->setPosition({ 355.f + m_panX, 220.f + m_panY }); autosave(); }

    void onToggleGrid(CCObject*) {
        m_gridEnabled = !m_gridEnabled;
        rebuildCanvas();
        autosave();
    }

    void onToggleSnap(CCObject*) {
        m_snapToGrid = !m_snapToGrid;
        refreshLayerInfo();
        autosave();
    }

    void onToggleGuides(CCObject*) {
        m_centerGuides = !m_centerGuides;
        rebuildCanvas();
        autosave();
    }

    void onToggleTransparent(CCObject*) {
        m_transparentBackground = !m_transparentBackground;
        rebuildCanvas();
        autosave();
    }

    void onNextBackground(CCObject*) {
        m_backgroundIndex = (m_backgroundIndex + 1) % 4;
        rebuildCanvas();
        autosave();
    }

    void onNextColor(CCObject*) {
        if (m_layers.empty()) return;
        pushUndo();
        m_colorIndex = (m_colorIndex + 1) % static_cast<int>(m_palette.size());
        const auto color = m_palette[m_colorIndex];
        auto indices = selectedIndices();
        for (int index : indices) {
            auto& layer = m_layers[index];
            if (layer.locked) continue;
            layer.red = static_cast<GLubyte>(color.r * 255.f);
            layer.green = static_cast<GLubyte>(color.g * 255.f);
            layer.blue = static_cast<GLubyte>(color.b * 255.f);
        }
        rebuildCanvas();
        refreshLayers();
        autosave();
    }

    void adjustColor(int channel, int amount) {
        if (m_layers.empty()) return;
        pushUndo();
        auto indices = selectedIndices();
        for (int index : indices) {
            auto& layer = m_layers[index];
            if (layer.locked) continue;
            if (channel == 0) layer.red = static_cast<GLubyte>(std::max(0, std::min(255, static_cast<int>(layer.red) + amount)));
            if (channel == 1) layer.green = static_cast<GLubyte>(std::max(0, std::min(255, static_cast<int>(layer.green) + amount)));
            if (channel == 2) layer.blue = static_cast<GLubyte>(std::max(0, std::min(255, static_cast<int>(layer.blue) + amount)));
        }
        rebuildCanvas();
        autosave();
    }

    void onRedDown(CCObject*) { adjustColor(0, -10); }
    void onRedUp(CCObject*) { adjustColor(0, 10); }
    void onGreenDown(CCObject*) { adjustColor(1, -10); }
    void onGreenUp(CCObject*) { adjustColor(1, 10); }
    void onBlueDown(CCObject*) { adjustColor(2, -10); }
    void onBlueUp(CCObject*) { adjustColor(2, 10); }

    void onThinner(CCObject*) {
        if (m_layers.empty()) return;
        pushUndo();
        for (int index : selectedIndices()) if (!m_layers[index].locked) m_layers[index].outline = std::max(0.f, m_layers[index].outline - 1.f);
        rebuildCanvas();
        autosave();
    }

    void onThicker(CCObject*) {
        if (m_layers.empty()) return;
        pushUndo();
        for (int index : selectedIndices()) if (!m_layers[index].locked) m_layers[index].outline = std::min(16.f, m_layers[index].outline + 1.f);
        rebuildCanvas();
        autosave();
    }

    void onToggleInnerOutline(CCObject*) {
        if (m_layers.empty()) return;
        pushUndo();
        for (int index : selectedIndices()) if (!m_layers[index].locked) m_layers[index].innerOutline = !m_layers[index].innerOutline;
        rebuildCanvas();
        autosave();
    }

    void onToggleOuterOutline(CCObject*) {
        if (m_layers.empty()) return;
        pushUndo();
        for (int index : selectedIndices()) if (!m_layers[index].locked) m_layers[index].outerOutline = !m_layers[index].outerOutline;
        rebuildCanvas();
        autosave();
    }

    void onNextShape(CCObject*) {
        if (m_layers.empty()) return;
        pushUndo();
        for (int index : selectedIndices()) {
            if (!m_layers[index].locked && m_layers[index].kind == LayerKind::Shape) m_layers[index].shape = (m_layers[index].shape + 1) % static_cast<int>(m_shapeNames.size());
        }
        rebuildCanvas();
        autosave();
    }

    void onFlipHorizontal(CCObject*) {
        auto indices = selectedIndices();
        if (indices.empty()) return;
        pushUndo();
        for (int index : indices) {
            auto& layer = m_layers[index];
            if (layer.locked || layer.kind != LayerKind::Image) continue;
            layer.flipX = !layer.flipX;
            setLayerProperties(layer);
        }
        autosave();
    }

    void onFlipVertical(CCObject*) {
        auto indices = selectedIndices();
        if (indices.empty()) return;
        pushUndo();
        for (int index : indices) {
            auto& layer = m_layers[index];
            if (layer.locked || layer.kind != LayerKind::Image) continue;
            layer.flipY = !layer.flipY;
            setLayerProperties(layer);
        }
        autosave();
    }

    void onUndo(CCObject*) {
        if (m_undo.empty()) return;
        m_redo.push_back(captureState());
        auto state = m_undo.back();
        m_undo.pop_back();
        restoreState(state);
        autosave();
    }

    void onRedo(CCObject*) {
        if (m_redo.empty()) return;
        m_undo.push_back(captureState());
        auto state = m_redo.back();
        m_redo.pop_back();
        restoreState(state);
        autosave();
    }

    void onSaveProject(CCObject*) {
        if (saveProjectTo(projectPath())) {
            showMessage("Project Saved", "Saved to the Noctaly Texture Maker mod save folder.");
        }
        else {
            showMessage("Save Failed", "Could not write the project file.");
        }
    }

    void onLoadProject(CCObject*) {
        if (!loadProjectFrom(projectPath())) {
            showMessage("Load Failed", "No valid Noctaly project was found in the mod save folder.");
        }
    }

    void onNewProject(CCObject*) {
        pushUndo();
        for (auto& layer : m_layers) {
            if (layer.node && m_canvas) m_canvas->removeChild(layer.node, true);
        }
        m_layers.clear();
        m_selectedLayer = 0;
        m_layerListOffset = 0;
        m_multiSelected.clear();
        m_zoom = 1.f;
        m_panX = 0.f;
        m_panY = 0.f;
        m_transparentBackground = false;
        m_backgroundIndex = 0;
        m_canvasSize = 220.f;
        m_gridEnabled = true;
        m_snapToGrid = false;
        m_centerGuides = true;
        rebuildCanvas();
        refreshLayers();
        autosave();
    }

    bool exportLayers(const std::vector<int>& indices, const std::filesystem::path& file, bool includeBackground = true) {
        std::error_code ec;
        std::filesystem::create_directories(file.parent_path(), ec);

        auto render = CCRenderTexture::create(
            static_cast<unsigned int>(m_canvasSize),
            static_cast<unsigned int>(m_canvasSize)
        );
        if (!render) return false;

        auto root = CCNode::create();
        if (includeBackground && !m_transparentBackground) {
            const ccColor4B backgrounds[] = {
                ccc4(35, 25, 52, 255), ccc4(245, 245, 250, 255),
                ccc4(45, 48, 58, 255), ccc4(255, 232, 205, 255)
            };
            auto background = CCLayerColor::create(
                backgrounds[m_backgroundIndex % 4], m_canvasSize, m_canvasSize
            );
            root->addChild(background, 0);
        }

        for (int index : indices) {
            if (index < 0 || index >= static_cast<int>(m_layers.size())) continue;
            const auto& source = m_layers[index];
            if (!source.visible) continue;
            TextureLayer copy = source;
            copy.node = nullptr;
            auto node = createNodeForLayer(copy);
            if (!node) continue;
            node->setPosition({ m_canvasSize / 2.f + copy.x, m_canvasSize / 2.f + copy.y });
            root->addChild(node, LAYER_Z_BASE + index);
        }

        render->beginWithClear(0.f, 0.f, 0.f, 0.f);
        root->visit();
        render->end();
        return render->saveToFile(file.string().c_str(), kCCImageFormatPNG);
    }

    void onExportCanvas(CCObject*) {
        std::vector<int> all;
        for (int i = 0; i < static_cast<int>(m_layers.size()); ++i) all.push_back(i);
        const auto file = exportPath() / "noctaly-texture.png";
        if (exportLayers(all, file)) {
            showMessage("Export Complete", std::string("PNG exported to:\n") + file.string());
        }
        else {
            showMessage("Export Failed", "Could not render the canvas to a PNG file.");
        }
    }

    void onExportSelected(CCObject*) {
        auto indices = selectedIndices();
        if (indices.empty()) return;
        const auto file = exportPath() / "noctaly-layer.png";
        if (exportLayers(indices, file, false)) {
            showMessage("Export Complete", std::string("Selected layer exported to:\n") + file.string());
        }
        else {
            showMessage("Export Failed", "Could not export the selected layer.");
        }
    }

    void onResetView(CCObject*) {
        m_zoom = 0.8f;
        m_panX = 0.f;
        m_panY = 0.f;
        m_canvas->setScale(m_zoom);
        m_canvas->setPosition({ 355.f, 220.f });
        autosave();
    }

    bool init() {
        if (!Popup::init(560.f, 460.f)) return false;
        this->setTitle("Noctaly's Texture Maker");

        auto subtitle = CCLabelBMFont::create("2D TEXTURE EDITOR", "goldFont.fnt");
        subtitle->setScale(0.42f);
        subtitle->setPosition({ 280.f, 414.f });
        m_mainLayer->addChild(subtitle);

        m_canvas = CCNode::create();
        m_canvas->setPosition({ 355.f, 220.f });
        m_mainLayer->addChild(m_canvas, 1);

        auto canvasTouch = CanvasTouchLayer::create();
        canvasTouch->setPosition({ 0.f, 0.f });
        canvasTouch->setContentSize({ 560.f, 460.f });
        canvasTouch->onBegin = [this](CCPoint point) {
            return handleCanvasTouchBegin(point);
        };
        canvasTouch->onMove = [this](CCPoint previous, CCPoint current) {
            handleCanvasTouchMove(previous, current);
        };
        canvasTouch->onEnd = [this]() {
            handleCanvasTouchEnd();
        };
        m_mainLayer->addChild(canvasTouch, 2);

        auto menu = CCMenu::create();
        menu->setPosition({ 0.f, 0.f });

        // Help button is kept in the upper-right corner for quick access.
        addEditorButton(menu, "?", menu_selector(TextureMakerPopup::onShowGuide), 535.f, 414.f);

        // Project and content actions.
        addEditorButton(menu, "New", menu_selector(TextureMakerPopup::onNewProject), 48.f, 385.f);
        addEditorButton(menu, "Shape", menu_selector(TextureMakerPopup::onAddShape), 108.f, 385.f);
        addEditorButton(menu, "Text", menu_selector(TextureMakerPopup::onAddText), 166.f, 385.f);
        addEditorButton(menu, "Import", menu_selector(TextureMakerPopup::onImportImage), 224.f, 385.f);
        addEditorButton(menu, "Save", menu_selector(TextureMakerPopup::onSaveProject), 282.f, 385.f);
        addEditorButton(menu, "Load", menu_selector(TextureMakerPopup::onLoadProject), 340.f, 385.f);
        addEditorButton(menu, "Export", menu_selector(TextureMakerPopup::onExportCanvas), 400.f, 385.f);
        addEditorButton(menu, "Layer PNG", menu_selector(TextureMakerPopup::onExportSelected), 486.f, 385.f, 0.23f);

        // Layer actions.
        addEditorButton(menu, "Duplicate", menu_selector(TextureMakerPopup::onDuplicateLayer), 65.f, 350.f, 0.23f);
        addEditorButton(menu, "Copy", menu_selector(TextureMakerPopup::onCopyLayer), 130.f, 350.f);
        addEditorButton(menu, "Paste", menu_selector(TextureMakerPopup::onPasteLayer), 185.f, 350.f);
        addEditorButton(menu, "Rename", menu_selector(TextureMakerPopup::onRenameLayer), 245.f, 350.f, 0.23f);
        addEditorButton(menu, "Lock", menu_selector(TextureMakerPopup::onToggleLock), 300.f, 350.f);
        addEditorButton(menu, "Group", menu_selector(TextureMakerPopup::onGroupLayers), 355.f, 350.f);
        addEditorButton(menu, "Ungroup", menu_selector(TextureMakerPopup::onUngroupLayers), 420.f, 350.f, 0.23f);
        addEditorButton(menu, "Multi", menu_selector(TextureMakerPopup::onToggleMultiSelect), 490.f, 350.f);

        addEditorButton(menu, "List-", menu_selector(TextureMakerPopup::onLayerListPrevious), 22.f, 286.f, 0.22f);
        addEditorButton(menu, "List+", menu_selector(TextureMakerPopup::onLayerListNext), 135.f, 286.f, 0.22f);
        addEditorButton(menu, "Replace", menu_selector(TextureMakerPopup::onReplaceImage), 235.f, 286.f, 0.22f);
        addEditorButton(menu, "Merge", menu_selector(TextureMakerPopup::onMergeLayers), 310.f, 286.f, 0.22f);
        addEditorButton(menu, "Up", menu_selector(TextureMakerPopup::onMoveLayerUp), 45.f, 316.f);
        addEditorButton(menu, "Down", menu_selector(TextureMakerPopup::onMoveLayerDown), 100.f, 316.f);
        addEditorButton(menu, "Show/Hide", menu_selector(TextureMakerPopup::onToggleVisibility), 175.f, 316.f, 0.23f);
        addEditorButton(menu, "Delete", menu_selector(TextureMakerPopup::onDeleteLayer), 245.f, 316.f);
        addEditorButton(menu, "Undo", menu_selector(TextureMakerPopup::onUndo), 310.f, 316.f);
        addEditorButton(menu, "Redo", menu_selector(TextureMakerPopup::onRedo), 365.f, 316.f);
        addEditorButton(menu, "Shape Next", menu_selector(TextureMakerPopup::onNextShape), 440.f, 316.f, 0.23f);
        addEditorButton(menu, "Tint", menu_selector(TextureMakerPopup::onNextColor), 505.f, 316.f);

        // Transform and image sizing.
        addEditorButton(menu, "X-", menu_selector(TextureMakerPopup::onMoveLeft), 42.f, 64.f);
        addEditorButton(menu, "X+", menu_selector(TextureMakerPopup::onMoveRight), 88.f, 64.f);
        addEditorButton(menu, "Y+", menu_selector(TextureMakerPopup::onMoveUp), 134.f, 64.f);
        addEditorButton(menu, "Y-", menu_selector(TextureMakerPopup::onMoveDown), 180.f, 64.f);
        addEditorButton(menu, "Center", menu_selector(TextureMakerPopup::onCenterLayer), 236.f, 64.f, 0.23f);
        addEditorButton(menu, "Scale-", menu_selector(TextureMakerPopup::onScaleDown), 300.f, 64.f, 0.23f);
        addEditorButton(menu, "Scale+", menu_selector(TextureMakerPopup::onScaleUp), 365.f, 64.f, 0.23f);
        addEditorButton(menu, "Rotate-", menu_selector(TextureMakerPopup::onRotateLeft), 430.f, 64.f, 0.23f);
        addEditorButton(menu, "Rotate+", menu_selector(TextureMakerPopup::onRotateRight), 500.f, 64.f, 0.23f);

        addEditorButton(menu, "Opacity-", menu_selector(TextureMakerPopup::onOpacityDown), 55.f, 35.f, 0.23f);
        addEditorButton(menu, "Opacity+", menu_selector(TextureMakerPopup::onOpacityUp), 120.f, 35.f, 0.23f);
        addEditorButton(menu, "R-", menu_selector(TextureMakerPopup::onRedDown), 175.f, 35.f);
        addEditorButton(menu, "R+", menu_selector(TextureMakerPopup::onRedUp), 215.f, 35.f);
        addEditorButton(menu, "G-", menu_selector(TextureMakerPopup::onGreenDown), 255.f, 35.f);
        addEditorButton(menu, "G+", menu_selector(TextureMakerPopup::onGreenUp), 295.f, 35.f);
        addEditorButton(menu, "B-", menu_selector(TextureMakerPopup::onBlueDown), 335.f, 35.f);
        addEditorButton(menu, "B+", menu_selector(TextureMakerPopup::onBlueUp), 375.f, 35.f);
        addEditorButton(menu, "Outline-", menu_selector(TextureMakerPopup::onThinner), 430.f, 35.f, 0.22f);
        addEditorButton(menu, "Outline+", menu_selector(TextureMakerPopup::onThicker), 500.f, 35.f, 0.22f);

        // Canvas view and appearance.
        addEditorButton(menu, "Size-", menu_selector(TextureMakerPopup::onCanvasSmaller), 58.f, 100.f);
        addEditorButton(menu, "Size+", menu_selector(TextureMakerPopup::onCanvasLarger), 108.f, 100.f);
        addEditorButton(menu, "Zoom-", menu_selector(TextureMakerPopup::onZoomOut), 165.f, 100.f);
        addEditorButton(menu, "Zoom+", menu_selector(TextureMakerPopup::onZoomIn), 220.f, 100.f);
        addEditorButton(menu, "Pan L", menu_selector(TextureMakerPopup::onPanLeft), 275.f, 100.f, 0.23f);
        addEditorButton(menu, "Pan R", menu_selector(TextureMakerPopup::onPanRight), 325.f, 100.f, 0.23f);
        addEditorButton(menu, "Pan U", menu_selector(TextureMakerPopup::onPanUp), 375.f, 100.f, 0.23f);
        addEditorButton(menu, "Pan D", menu_selector(TextureMakerPopup::onPanDown), 425.f, 100.f, 0.23f);
        addEditorButton(menu, "Grid", menu_selector(TextureMakerPopup::onToggleGrid), 465.f, 100.f);
        addEditorButton(menu, "Snap", menu_selector(TextureMakerPopup::onToggleSnap), 505.f, 100.f);
        addEditorButton(menu, "Guides", menu_selector(TextureMakerPopup::onToggleGuides), 545.f, 100.f, 0.2f);

        addEditorButton(menu, "BG", menu_selector(TextureMakerPopup::onNextBackground), 30.f, 128.f);
        addEditorButton(menu, "Transparent", menu_selector(TextureMakerPopup::onToggleTransparent), 90.f, 128.f, 0.23f);
        addEditorButton(menu, "Reset View", menu_selector(TextureMakerPopup::onResetView), 180.f, 128.f, 0.23f);
        addEditorButton(menu, "Inner", menu_selector(TextureMakerPopup::onToggleInnerOutline), 255.f, 128.f);
        addEditorButton(menu, "Outer", menu_selector(TextureMakerPopup::onToggleOuterOutline), 315.f, 128.f);
        addEditorButton(menu, "Edit Text", menu_selector(TextureMakerPopup::onEditText), 410.f, 128.f, 0.23f);
        addEditorButton(menu, "Flip X", menu_selector(TextureMakerPopup::onFlipHorizontal), 470.f, 128.f, 0.22f);
        addEditorButton(menu, "Flip Y", menu_selector(TextureMakerPopup::onFlipVertical), 520.f, 128.f, 0.22f);

        m_mainLayer->addChild(menu, 10);

        // Restore the autosaved project when the editor opens.
        std::error_code ec;
        if (std::filesystem::exists(projectPath(), ec)) {
            if (!loadProjectFrom(projectPath())) {
                rebuildCanvas();
                refreshLayers();
            }
        }
        else {
            rebuildCanvas();
            refreshLayers();
        }

        return true;
    }

public:
    static TextureMakerPopup* create() {
        auto ret = new TextureMakerPopup();
        if (ret && ret->init()) {
            ret->autorelease();
            return ret;
        }
        CC_SAFE_DELETE(ret);
        return nullptr;
    }
};

class $modify(NoctalyMenuLayer, MenuLayer) {
    void onOpenTextureMaker(CCObject*) {
        if (auto popup = TextureMakerPopup::create()) popup->show();
    }

    bool init() {
        if (!MenuLayer::init()) return false;

        auto menu = CCMenu::create();
        menu->setID("noctaly-texture-maker-menu");

        auto label = CCLabelBMFont::create("TM", "goldFont.fnt");
        label->setScale(0.65f);
        auto button = CCMenuItemSpriteExtra::create(
            label,
            this,
            menu_selector(NoctalyMenuLayer::onOpenTextureMaker)
        );
        button->setID("noctaly-texture-maker-button");
        menu->addChild(button);
        menu->setPosition({ 42.f, 42.f });
        this->addChild(menu, 100);
        return true;
    }
};

$on_mod(Loaded) {
    log::info("Noctaly's Texture Maker loaded!");
}

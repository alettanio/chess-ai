#include "Slate/Painter.hpp"
#include "Slate/Icons.hpp"
#include "Slate/Tree.hpp"
#include "PWidget/Widgets.hpp"
#include <cmath>
#include <limits>

#include <unordered_map>
#include <cstring>

namespace BPP {
namespace Slate {

static std::vector<Vertex_hud> s_CpuHudVertices;
static std::vector<uint16_t>   s_CpuHudIndices;

HudQuadData AppendQuad(const glm::vec2& pos, const glm::vec2& size, const glm::vec4& color, uint16_t baseIndex) {
    HudQuadData quad;
    if (baseIndex > static_cast<uint16_t>(std::numeric_limits<uint16_t>::max() - 3)) return quad;
    quad.vertices.reserve(4);

    hvec2 flatUV = PackHalf2x16Bits(glm::vec2(0.0f, 0.0f));

    quad.vertices.push_back({ pos, flatUV, color });
    quad.vertices.push_back({ glm::vec2(pos.x + size.x, pos.y), flatUV, color });
    quad.vertices.push_back({ glm::vec2(pos.x + size.x, pos.y + size.y), flatUV, color });
    quad.vertices.push_back({ glm::vec2(pos.x, pos.y + size.y), flatUV, color });

    quad.indices = {
        static_cast<uint16_t>(0 + baseIndex), static_cast<uint16_t>(1 + baseIndex), static_cast<uint16_t>(2 + baseIndex),
        static_cast<uint16_t>(0 + baseIndex), static_cast<uint16_t>(2 + baseIndex), static_cast<uint16_t>(3 + baseIndex)
    };
    return quad;
}

namespace {
struct LayoutEntry {
    FRect rect;
    FVector2D parent,desired;
};
struct LayoutMap {
    std::unordered_map<const Widget*,LayoutEntry> entries;
    std::string previous,current;
    /** @brief Include sibling sizing rules because grid and box children share available space. */
    void Inspect(Widget* w){
        if(!w)return;
        auto add=[&](const auto& value){current.append(reinterpret_cast<const char*>(&value),sizeof(value));};
        add(w);add(w->VisibilityState);
        if(auto* s=dynamic_cast<CanvasPanelSlot*>(w->Slot)){add(s->LayoutData);add(s->bAutoSize);}
        if(auto* s=dynamic_cast<GridSlot*>(w->Slot)){
            add(s->Row);add(s->RowSpan);add(s->Column);add(s->ColumnSpan);add(s->Padding);
            add(s->Nudge);add(s->HorizontalAlignment);add(s->VerticalAlignment);add(s->DesiredSize);
        }
        if(auto* s=dynamic_cast<HorizontalBoxSlot*>(w->Slot)){
            add(s->Padding);add(s->Size.SizeRule);add(s->Size.Value);
            add(s->HorizontalAlignment);add(s->VerticalAlignment);add(s->DesiredSize);
        }
        if(auto* grid=dynamic_cast<GridPanel*>(w)){
            add(grid->ColumnFill.num());add(grid->RowFill.num());
            for(int i=0;i<grid->ColumnFill.num();++i)add(grid->ColumnFill[i]);
            for(int i=0;i<grid->RowFill.num();++i)add(grid->RowFill[i]);
        }
        if(auto* b=dynamic_cast<Border*>(w)){add(b->Padding);add(b->HorizontalAlignment);add(b->DesiredSizeScale);}
        if(auto* sw=dynamic_cast<WidgetSwitcher*>(w))add(sw->ActiveWidgetIndex);
        if(auto* panel=dynamic_cast<Panel*>(w)){
            add(panel->GetChildrenCount());
            for(int i=0;i<panel->GetChildrenCount();++i)Inspect(panel->GetChildAt(i));
        }
    }
    void Update(InvalidationBox& box){
        current.clear();Inspect(&box);
        if(current!=previous){entries.clear();++box.Generation;previous.swap(current);}
    }
};
void RasterizeTriangle(const Vertex_hud&,const Vertex_hud&,const Vertex_hud&,uint32_t*,uint32_t,uint32_t,FFontAlphaCallback,void*,bool=false);
glm::vec2 UnpackUv(const hvec2&);
}
namespace {
uint64_t s_PaintPass=0;
std::vector<FPopup> s_Popups;
FOverlayPainter s_Overlay=nullptr;
float s_InterfaceScale=1;
void* s_OverlayData=nullptr;

/** @brief Only automatic and aligned slots read the desired size. Skip measuring text for the others. */
bool NeedsDesiredSize(const PanelSlot* slot){
    if(auto* canvas=dynamic_cast<const CanvasPanelSlot*>(slot))return canvas->bAutoSize;
    return true;
}
struct PaintContext {
    SLayer& layer;
    FPainter& painter;
    FVector2D screen;
    const RenderTargets* targets;
};
/** @brief Children of a retained image were not painted now but stay where they were. */
void KeepAlive(SLayer& layer,SWidget& node,uint64_t pass,FVector2D moved){
    for(auto index:node.children){
        auto& child=layer.nodes[index];
        if(child.pass!=pass)continue;
        child.pass=s_PaintPass;
        child.geometry.X+=moved.X;child.geometry.Y+=moved.Y;
        child.clip.X+=moved.X;child.clip.Y+=moved.Y;
        KeepAlive(layer,child,pass,moved);
    }
}
/** @brief Move layout results of a scaled subtree to window coordinates. */
void ScaleNodes(SLayer& layer,SWidget& node,FVector2D origin,FVector2D scale,FRect clip){
    for(auto index:node.children){
        auto& child=layer.nodes[index];
        if(child.pass!=s_PaintPass)continue;
        for(auto* r:{&child.geometry,&child.clip})
            *r={origin.X+(r->X-origin.X)*scale.X,origin.Y+(r->Y-origin.Y)*scale.Y,r->Width*scale.X,r->Height*scale.Y};
        child.clip=Intersect(child.clip,clip);
        child.scale={child.scale.X*scale.X,child.scale.Y*scale.Y};
        ScaleNodes(layer,child,origin,scale,clip);
    }
}
/** @brief Tint everything drawn after a mark. Images keep their texture index in the red channel. */
void Tint(FPainter& painter,size_t first,glm::vec4 color){
    if(color==glm::vec4(1))return;
    for(size_t i=first;i<painter.vertices.size();++i){
        auto& v=painter.vertices[i];
        if(UnpackUv(v.uv).x>=-2.5f)v.color*=color;
        else v.color.a*=color.a;
    }
}

/** @brief Place, paint and clip one widget with its children. */
void PaintNode(PaintContext& context,size_t index,FRect parentRect,FRect clip,LayoutMap* cache,const FRect* arranged=nullptr){
    auto& layer=context.layer;
    auto& painter=context.painter;
    auto& node=layer.nodes[index];
    auto* widget=node.Source;
    if(!widget||!widget->IsVisible())return;

    FRect rect;
    const auto& transform=widget->RenderTransform;
    if(!widget->Slot)rect=parentRect;
    else{
        if(arranged)rect=*arranged;
        else{
            const FVector2D parentSize(parentRect.Width,parentRect.Height);
            const auto desired=NeedsDesiredSize(widget->Slot)?widget->ComputeDesiredSize():FVector2D(100.f,32.f);
            if(cache){
                auto& entries=cache->entries;
                auto it=entries.find(widget);
                if(it!=entries.end()&&it->second.parent.X==parentSize.X&&it->second.parent.Y==parentSize.Y&&
                   it->second.desired.X==desired.X&&it->second.desired.Y==desired.Y)
                    rect=it->second.rect;
                else{
                    rect=CalculateChildGeometry(parentSize,widget->Slot,desired);
                    entries[widget]={rect,parentSize,desired};
                }
            }else rect=CalculateChildGeometry(parentSize,widget->Slot,desired);
        }
        rect.X+=parentRect.X;rect.Y+=parentRect.Y;
    }
    rect.X+=transform.Translation.X;rect.Y+=transform.Translation.Y;
    rect.Width*=transform.Scale.X;rect.Height*=transform.Scale.Y;

    const auto previousPass=node.pass;
    const FVector2D moved{rect.X-node.geometry.X,rect.Y-node.geometry.Y};
    node.geometry=rect;node.clip=clip;node.scale={1.f,1.f};node.pass=s_PaintPass;
    const float opacity=std::clamp(widget->RenderOpacity,0.f,1.f);
    const auto start=painter.Position();

    auto* user=node.As<UserWidget>();
    auto* switcher=node.As<WidgetSwitcher>();
    auto* retainer=node.As<RetainerBox>();
    if(auto* invalidation=node.As<InvalidationBox>()){
        if(!invalidation->CanCache)cache=nullptr;
        else{
            if(!invalidation->LayoutCache)invalidation->LayoutCache=std::make_shared<LayoutMap>();
            cache=static_cast<LayoutMap*>(invalidation->LayoutCache.get());
            cache->Update(*invalidation);
        }
    }
    if(user){
        const auto& p=user->Padding;
        rect.X+=p.Left;rect.Y+=p.Top;
        rect.Width=std::max(0.f,rect.Width-p.Left-p.Right);
        rect.Height=std::max(0.f,rect.Height-p.Top-p.Bottom);
    }

    // Widgets outside the visible area keep their geometry but produce no vertices.
    // Rotated widgets are always painted because their corners may still be visible.
    const bool angled=transform.Angle!=0||transform.Shear.X!=0||transform.Shear.Y!=0;
    const auto visible=Intersect(rect,clip);
    const bool culled=!angled&&(visible.Width<=0||visible.Height<=0)&&(rect.Width>0&&rect.Height>0);
    const bool dimmed=!widget->bIsEnabled&&widget->SupportsKeyboardFocus();
    if(!culled){
        painter.opacity=opacity*(dimmed?.5f:1.f);
        if(auto paint=ResolvePainter(node))paint(painter,node,rect);
        if(widget->FrameThickness>0)painter.Outline(rect,0,widget->FrameThickness,ToColor(widget->FrameColor));
        if(widget->bHasKeyboardFocus&&IsFocusOutlineVisible())painter.Outline(Inset(rect,-2,-2),4,1.5f,{.13f,.62f,.53f,.9f});
        painter.opacity=1.f;
    }
    if(widget->PopupItemCount()>0){
        // Lists are always painted in units of the interface.
        const float by=context.layer.Game?1/s_InterfaceScale:1;
        const FRect anchor{rect.X*by,rect.Y*by,rect.Width*by,rect.Height*by};
        s_Popups.push_back({widget,anchor,PlacePopup(*widget,anchor,context.screen),node.id});
    }

    if(!node.children.empty()||retainer){
        const auto childStart=painter.Position();
        auto* scroll=node.As<ScrollBox>();
        const bool clips=scroll||(node.arranged&&node.arranged->ClipsChildren());
        const auto inner=clips?Intersect(rect,clip):clip;
        std::vector<FRect> places;
        if(node.arranged)node.arranged->Arrange({rect.Width,rect.Height},places);
        else if(scroll)scroll->Arrange({rect.Width,rect.Height},places);
        const auto scale=node.arranged?node.arranged->ContentScale({rect.Width,rect.Height}):FVector2D(1.f,1.f);
        const bool scaled=scale.X!=1.f||scale.Y!=1.f;

        auto children=[&](PaintContext& target){
            // Clipping happens after scaling, so scaled content is tested later.
            const FRect area=scaled?FRect{-1e6f,-1e6f,2e6f,2e6f}:inner;
            auto* panel=dynamic_cast<Panel*>(widget);
            int32_t slot=0;
            for(auto child:node.children){
                auto* source=layer.nodes[child].Source;
                if(switcher&&source!=switcher->GetActiveWidget())continue;
                const FRect* place=nullptr;
                if(!places.empty()){
                    // Both lists have the same order, so the search continues from the last child.
                    while(slot<panel->GetChildrenCount()&&panel->GetChildAt(slot)!=source)++slot;
                    if(size_t(slot)>=places.size()||(node.arranged&&!node.arranged->IsChildShown(slot)))continue;
                    place=&places[size_t(slot)];
                }
                PaintNode(target,child,rect,area,cache,place);
            }
        };
        bool flattened=false;
        const auto* targets=context.targets;
        if(retainer&&targets&&targets->upload&&rect.Width>0&&rect.Height>0&&rect.Width<=4096&&rect.Height<=4096){
            auto& box=*retainer;
            uint32_t w=uint32_t(std::ceil(rect.Width)),h=uint32_t(std::ceil(rect.Height));
            if(box.NeedsRender(targets->frame)||box.Width!=w||box.Height!=h){
                std::vector<Vertex_hud> vertices;
                std::vector<uint16_t> indices;
                FPainter offscreen(vertices,indices,painter.text,painter.userData);
                PaintContext target{layer,offscreen,context.screen,nullptr};
                children(target);
                bool external=false;
                for(auto& v:vertices){
                    v.pos-=glm::vec2(rect.X,rect.Y);
                    if(UnpackUv(v.uv).x<-2.5f)external=true;
                }
                // GPU-only thumbnails cannot be sampled by the software render target.
                if(!external){
                    box.Pixels.assign(size_t(w)*h,0);
                    for(size_t i=0;i+2<indices.size();i+=3)
                        RasterizeTriangle(vertices[indices[i]],vertices[indices[i+1]],vertices[indices[i+2]],
                            box.Pixels.data(),w,h,targets->alpha,painter.userData,true);
                    box.TextureId=targets->upload(box.Pixels.data(),w,h,box.TextureId,painter.userData);
                    box.Width=w;box.Height=h;box.LastFrame=targets->frame;
                }else box.RequestRender();
            }else KeepAlive(layer,node,previousPass,moved);
            if(box.TextureId!=UINT32_MAX&&box.LastFrame!=UINT64_MAX){
                painter.TexturedBox(rect,box.TextureId,{1,1,1,opacity});
                flattened=true;
            }
        }
        if(!flattened)children(context);
        if(scaled){
            const glm::vec2 origin(rect.X,rect.Y);
            painter.Transform(childStart,origin,{scale.X,scale.Y});
            ScaleNodes(layer,node,{rect.X,rect.Y},scale,inner);
        }
        if(clips)painter.Clip(childStart,rect);
        if(auto* border=node.As<Border>()){
            const auto& c=border->ContentColorAndOpacity;
            const float dim=!border->bIsEnabled&&border->bShowEffectWhenDisable?.55f:1.f;
            Tint(painter,childStart.vertices,{c.R*dim,c.G*dim,c.B*dim,c.A*opacity});
        }else if(user){
            const auto& c=user->ColorAndOpacity;
            const auto& f=user->ForegroundColor;
            Tint(painter,start.vertices,{c.R,c.G,c.B,c.A*opacity});
            // Only glyphs have positive atlas coordinates. Icons stand in the range from -2 to -1 and follow the text.
            if(f.R!=1||f.G!=1||f.B!=1||f.A!=1)for(size_t i=start.vertices;i<painter.vertices.size();++i)
                if(auto& v=painter.vertices[i];UnpackUv(v.uv).x>0||(UnpackUv(v.uv).x<-.5f&&UnpackUv(v.uv).x>=-2.5f))v.color*=glm::vec4(f.R,f.G,f.B,f.A);
        }else if(!flattened)Tint(painter,childStart.vertices,{1,1,1,opacity});
    }
    if(angled){
        const glm::vec2 pivot(rect.X+rect.Width*widget->RenderTransformPivot.X,rect.Y+rect.Height*widget->RenderTransformPivot.Y);
        if(transform.Shear.X!=0||transform.Shear.Y!=0)for(size_t i=start.vertices;i<painter.vertices.size();++i){
            auto& p=painter.vertices[i].pos;
            p+=glm::vec2((p.y-pivot.y)*transform.Shear.X,(p.x-pivot.x)*transform.Shear.Y);
        }
        if(transform.Angle!=0)painter.Rotate(start,pivot,transform.Angle);
    }
}

void PaintLayers(const HudDraw& hud,FRect rect,FTextRenderCallback callback,void* data,const RenderTargets* targets){
    ++s_PaintPass;
    s_Popups.clear();
    ResetRepaint();
    FPainter painter(s_CpuHudVertices,s_CpuHudIndices,callback,data);
    const float scale=s_InterfaceScale;
    const FRect area{rect.X/scale,rect.Y/scale,rect.Width/scale,rect.Height/scale};
    const FVector2D screen(area.X+area.Width,area.Y+area.Height);
    auto paint=[&](SLayer& layer){
        PaintContext context{layer,painter,screen,targets};
        const auto from=painter.Position();
        if(layer.Game&&hud.gameArea.Width>0){
            // The game has the pixels of its picture. Input sees its widgets in the units of the interface.
            painter.pixelScale=1;
            SetTextScale(1);
            for(auto root:layer.roots)PaintNode(context,root,hud.gameArea,hud.gameArea,nullptr);
            if(scale!=1)for(auto& node:layer.nodes)if(node.pass==s_PaintPass){
                for(auto* r:{&node.geometry,&node.clip})*r={r->X/scale,r->Y/scale,r->Width/scale,r->Height/scale};
                node.scale={node.scale.X/scale,node.scale.Y/scale};
            }
            SetTextScale(scale);
            return;
        }
        painter.pixelScale=scale;
        for(auto root:layer.roots)PaintNode(context,root,area,area,nullptr);
        if(scale!=1)painter.Transform(from,{0,0},{scale,scale});
    };
    for(auto* layer:hud.slateLayers)paint(*layer);
    if(!hud.rootWidgets.empty()){
        SLayer transient(hud);
        paint(transient);
    }
    const auto from=painter.Position();
    painter.pixelScale=scale;
    for(const auto& popup:s_Popups)PaintPopup(painter,popup);
    if(s_Overlay)s_Overlay(painter,screen,s_OverlayData);
    if(scale!=1)painter.Transform(from,{0,0},{scale,scale});
}
}

const std::vector<FPopup>& PaintedPopups(){return s_Popups;}
uint64_t CurrentPaintPass(){return s_PaintPass;}
void SetInterfaceScale(float scale){s_InterfaceScale=std::clamp(scale,.25f,4.f);SetTextScale(s_InterfaceScale);}
float InterfaceScale(){return s_InterfaceScale;}
void SetOverlayPainter(FOverlayPainter painter,void* userData){s_Overlay=painter;s_OverlayData=userData;}

void AppendHudGeometry(
    const BPP::HudDraw& hud,
    FRect rootRect,
    FTextRenderCallback textCallback,
    void* userData)
{
    PaintLayers(hud,rootRect,textCallback,userData,nullptr);
}

void BuildHudGeometry(
    const BPP::HudDraw& hud,
    FVector2D screenSize,
    FTextRenderCallback textCallback,
    void* userData,const RenderTargets* targets)
{
    s_CpuHudVertices.clear();
    s_CpuHudIndices.clear();
    FIconAtlas::Get().BeginPaint();
    PaintLayers(hud,{0,0,screenSize.X,screenSize.Y},textCallback,userData,targets);
}

namespace {

float Edge(const glm::vec2& a, const glm::vec2& b, const glm::vec2& p)
{
    return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
}

glm::vec2 UnpackUv(const hvec2& packed)
{
    const uint32_t value = static_cast<uint32_t>(packed.x) |
                           (static_cast<uint32_t>(packed.y) << 16);
    return glm::unpackHalf2x16(value);
}

uint32_t PackRgb(float r, float g, float b)
{
    const auto channel = [](float value) {
        return static_cast<uint32_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return (channel(r) << 16) | (channel(g) << 8) | channel(b);
}

void BlendPixel(uint32_t* pixels, uint32_t width, uint32_t height,
                int x, int y, const glm::vec4& color, float coverage)
{
    if (x < 0 || y < 0 || x >= static_cast<int>(width) || y >= static_cast<int>(height)) return;

    const float alpha = std::clamp(color.a * coverage, 0.0f, 1.0f);
    if (alpha <= 0.0f) return;

    uint32_t& destination = pixels[static_cast<size_t>(y) * width + static_cast<size_t>(x)];
    const float dstR = static_cast<float>((destination >> 16) & 0xFF) / 255.0f;
    const float dstG = static_cast<float>((destination >> 8) & 0xFF) / 255.0f;
    const float dstB = static_cast<float>(destination & 0xFF) / 255.0f;
    const float inverse = 1.0f - alpha;

    destination = PackRgb(
        color.r * alpha + dstR * inverse,
        color.g * alpha + dstG * inverse,
        color.b * alpha + dstB * inverse
    );
}

void RasterizeTriangle(
    const Vertex_hud& v0,
    const Vertex_hud& v1,
    const Vertex_hud& v2,
    uint32_t* pixels,
    uint32_t width,
    uint32_t height,
    FFontAlphaCallback fontAlphaCallback,
    void* userData,bool rgba)
{
    const glm::vec2 p0 = v0.pos;
    const glm::vec2 p1 = v1.pos;
    const glm::vec2 p2 = v2.pos;
    const float area = Edge(p0, p1, p2);
    if (std::abs(area) < 0.0001f) return;
    // Pixels exactly on a shared edge belong to one of its two triangles, so translucent shapes have no seams.
    const auto owns = [area](const glm::vec2& a, const glm::vec2& b) {
        const glm::vec2 d = area > 0 ? b - a : a - b;
        return d.y > 0.0f || (d.y == 0.0f && d.x < 0.0f);
    };
    const bool own0 = owns(p1, p2), own1 = owns(p2, p0), own2 = owns(p0, p1);

    const int minX = (std::max)(0, static_cast<int>(std::floor(
        (std::min)(p0.x, (std::min)(p1.x, p2.x)))));
    const int maxX = (std::min)(static_cast<int>(width) - 1, static_cast<int>(std::ceil(
        (std::max)(p0.x, (std::max)(p1.x, p2.x)))));
    const int minY = (std::max)(0, static_cast<int>(std::floor(
        (std::min)(p0.y, (std::min)(p1.y, p2.y)))));
    const int maxY = (std::min)(static_cast<int>(height) - 1, static_cast<int>(std::ceil(
        (std::max)(p0.y, (std::max)(p1.y, p2.y)))));
    if (minX > maxX || minY > maxY) return;

    const glm::vec2 uv0 = UnpackUv(v0.uv);
    const glm::vec2 uv1 = UnpackUv(v1.uv);
    const glm::vec2 uv2 = UnpackUv(v2.uv);
    // Solid quads use a flat (0,0) UV. Font glyphs have atlas coordinates.
    const bool textured = uv0 != glm::vec2(0.0f) || uv1 != glm::vec2(0.0f) ||
                          uv2 != glm::vec2(0.0f);
    const float inverseArea = 1.0f / area;

    for (int y = minY; y <= maxY; ++y) {
        for (int x = minX; x <= maxX; ++x) {
            const glm::vec2 sample(static_cast<float>(x) + 0.5f,
                                   static_cast<float>(y) + 0.5f);
            const float w0 = Edge(p1, p2, sample) * inverseArea;
            const float w1 = Edge(p2, p0, sample) * inverseArea;
            const float w2 = Edge(p0, p1, sample) * inverseArea;
            if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
            if ((w0 == 0.0f && !own0) || (w1 == 0.0f && !own1) || (w2 == 0.0f && !own2)) continue;

            glm::vec4 color = v0.color * w0 + v1.color * w1 + v2.color * w2;
            const glm::vec2 uv = uv0 * w0 + uv1 * w1 + uv2 * w2;
            float coverage = 1.0f;
            if (uv.x < -0.5f && uv.x >= -2.5f) color *= FIconAtlas::Get().Sample(-uv.x - 1.0f, uv.y);
            else if (textured && fontAlphaCallback) {
                coverage = std::clamp(fontAlphaCallback(uv.x, uv.y, userData), 0.0f, 1.0f);
            }
            if(!rgba)BlendPixel(pixels,width,height,x,y,color,coverage);
            else{
                auto& dst=pixels[size_t(y)*width+x];
                glm::vec4 old=glm::unpackUnorm4x8(dst);
                float a=glm::clamp(color.a*coverage,0.f,1.f);
                float alpha=a+old.a*(1-a);
                if(alpha>0)dst=glm::packUnorm4x8(glm::vec4((glm::vec3(color)*a+glm::vec3(old)*old.a*(1-a))/alpha,alpha));
            }
        }
    }
}

} // namespace

void RenderCpuHud(
    uint32_t* outPixels,
    uint32_t width,
    uint32_t height,
    FFontAlphaCallback fontAlphaCallback,
    void* userData)
{
    if (!outPixels || width == 0 || height == 0) return;

    std::fill(outPixels, outPixels + static_cast<size_t>(width) * height,
              PackRgb(0.055f, 0.070f, 0.090f));

    for (size_t i = 0; i + 2 < s_CpuHudIndices.size(); i += 3) {
        const uint16_t i0 = s_CpuHudIndices[i];
        const uint16_t i1 = s_CpuHudIndices[i + 1];
        const uint16_t i2 = s_CpuHudIndices[i + 2];
        if (i0 >= s_CpuHudVertices.size() || i1 >= s_CpuHudVertices.size() ||
            i2 >= s_CpuHudVertices.size()) continue;
        RasterizeTriangle(s_CpuHudVertices[i0], s_CpuHudVertices[i1], s_CpuHudVertices[i2],
                          outPixels, width, height, fontAlphaCallback, userData);
    }
}

const Vertex_hud* GetVertexData() {
    return s_CpuHudVertices.data();
}

size_t GetVertexCount() {
    return s_CpuHudVertices.size();
}

size_t GetVertexDataSizeBytes() {
    return sizeof(Vertex_hud) * s_CpuHudVertices.size();
}

const uint16_t* GetIndexData() {
    return s_CpuHudIndices.data();
}

size_t GetIndexCount() {
    return s_CpuHudIndices.size();
}

size_t GetIndexDataSizeBytes() {
    return sizeof(uint16_t) * s_CpuHudIndices.size();
}

bool HasData() {
    return !s_CpuHudVertices.empty() && !s_CpuHudIndices.empty();
}

void ClearCpuBuffers() {
    // Retain capacity between frames instead of reallocating on every upload.
    s_CpuHudVertices.clear();
    s_CpuHudIndices.clear();
}

} // namespace Slate
} // namespace BPP
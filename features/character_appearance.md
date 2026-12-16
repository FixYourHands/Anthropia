# Feature: Character Appearance, Clothing & Palette Sprites *(Planned: client-side, any phase)*

## Overview
People are drawn today from about 15 primitive shapes each
(`WorldRenderer::draw_person_sprite`, `src/game_client/render/world_renderer.cpp`). That works
but cannot show clothing, era, role, or culture. This spec replaces the close-zoom person with
**indexed-palette sprites**: the technique SNES and GBA games used to get large visual variety
from a small amount of art.

The goal is readable variety at GBA/DS scale (`DECISIONS.md`), across 13 eras, at
high on-screen populations, with no clipping bugs and no per-person draw calls.

Design rules:

- **Whole outfits, not separate pieces.** Each outfit body is one complete sprite (body and
  garment together). There is no "nude base plus shirt plus pants" layering, so sleeves never
  miss arms and nothing needs to line up across frames.
- **Only two overlays:** a **head layer** (hair, hat, helmet) and a **held-item layer** (tool,
  weapon, basket). Each attaches to an anchor point stored per animation frame.
- **Color comes from palettes, not from art.** Sprites store palette indices. A shader picks
  the real colors, so one outfit sprite covers every skin tone, dye, and settlement color.
- **One batch for all people.** Every person uses the same atlas texture and the same shader.
  Per-person color choices travel in the vertex color, never in shader uniforms.
- **Appearance stays in `game_client`.** `sim_core` never knows what anything looks like. If
  clothing ever affects the simulation (warmth, armor), `sim_core` stores a small ID and the
  client maps it to art.

## What Exists Today
- **Tiles:** 32 × 16 isometric (`iso_projection.hpp`). People are about 15 px tall.
- **LOD:** `LodPolicy` (`lod_policy.hpp`) chooses `EntityDetail::Sprite`, `Silhouette`, or
  `Marker` from camera zoom alone. Micro draws the full person; Meso draws a simplified one.
- **Appearance:** `VisualTracker::person_appearance(PersonId, BiologicalSex)` derives
  `PersonAppearance { skin, skin_shadow, hair, hair_style }` deterministically from the ID.
- **Colors:** `tunic_color_for_type(CognitiveType)`, `settlement_color(color_idx)`, and
  `band_banner_color(color_idx)` in `world_renderer.cpp`.
- **Pose:** `VisualTracker` supplies `facing_right`, `bob_px`, and `is_moving`. Actions show a
  held item (spear for `Hunt`/`Defend`/`Attack`, basket for `Forage`).
- **Backend:** `IRenderBackend` can create, update, and destroy RGBA textures, but cannot draw
  a region of a texture or use a custom shader.
- **Art tooling:** `tools/sprite_extract/extract_sprites.py` packs an atlas (`texture.png`) and
  writes a TexturePacker-style `frames.json` that already includes a foot `pivot` per frame.
- **Not yet in `sim_core`:** an era enum or occupation/role field. Until they exist,
  appearance uses placeholder rules (see §6).

## Core Data & Mechanics

### 1. Indexed Sprites

Sprite pixels store a **palette index** instead of a color. The atlas is still an RGBA
texture: the index is in the red channel, and alpha is coverage.

Index layout (16 indices, 4 groups):

| Index | Meaning | Group |
| :-: | :--- | :--- |
| 0 | Transparent | — |
| 1 | Outline (fixed dark) | Fixed |
| 2–4 | Skin: light, mid, shadow | **Skin** |
| 5–6 | Hair: light, shadow | **Hair** |
| 7–9 | Main garment: light, mid, shadow | **Garment** |
| 10–11 | Secondary garment / leggings: light, shadow | **Garment** |
| 12–13 | Trim / sash / badge: light, shadow | **Trim** |
| 14–15 | Fixed materials (leather, metal) | Fixed |

The secondary garment uses the darker end of the garment ramp. A separate ramp can be added
later if the art needs it.

### 2. Palette Texture

A small texture (16 columns × up to 256 rows) where **each row is one color ramp**, such as
one skin tone, one hair color, one dye, or one settlement color. Rows are grouped:

| Rows | Contents | Source |
| :--- | :--- | :--- |
| Skin rows | ~12 skin ramps | Matches today's `PersonAppearance::skin` set |
| Hair rows | ~12 hair ramps | Matches today's `PersonAppearance::hair` set |
| Dye rows | Era- and culture-gated dyes (undyed hide, ochre, woad, indigo, …) | Art data |
| Trim rows | One per `settlement_color` / `band_banner_color` index | Existing color tables |

The palette is built at startup with `create_rgba_texture`. Adding a dye is a data change,
not new art.

### 3. Per-Person Palette Choice in the Vertex Color

Each sprite quad carries a tint color. Instead of tinting, its four bytes select palette rows:

```cpp
/// Packed into the quad's vertex color; read by the palette shader, never used as a tint.
struct PaletteSelect {
    std::uint8_t skin_row{0u};     // R
    std::uint8_t hair_row{0u};     // G
    std::uint8_t garment_row{0u};  // B
    std::uint8_t trim_row{0u};     // A
};
```

The fragment shader:

1. Reads the index from the atlas (point sampling, never filtered).
2. Finds the index's group from §1.
3. Takes that group's row from the matching vertex color channel
   (`round(channel * 255)`).
4. Looks up the color in the palette texture.

Because the per-person data is in the vertex, consecutive people share one texture, one
shader, and one batch. Uniforms are set once per frame, never per person.

Trade-off: the alpha channel is used as a row index, so a person cannot be faded with the tint.
If fading is needed (ghosts, fog of war), reserve a high trim-row range that the shader reads
as "trim row N, at 50% opacity".

### 4. Outfit Bodies, Heads & Held Items

| Layer | Content | Anchor | Count (first art pass) |
| :--- | :--- | :--- | :-: |
| **Outfit body** | Whole body + garment, per sex and build | Foot pivot (existing) | ~10 |
| **Head** | Hair styles, hats, hoods, helmets | `head` anchor per frame | ~12 |
| **Held item** | Spear, basket, digging stick, hammer, torch, … | `hand` anchor per frame | ~12 |

Draw order per person: shadow → outfit body → head → held item (held item goes behind the
body when facing away, once back-facing frames exist).

First art pass frames: idle, 2–4 walk frames, and one "working" frame per outfit, facing one
direction with `flip_x` for the other. More directions (S, SE, N) come later and only add
frames, not new systems.

`frames.json` gains per-frame anchors next to the existing `pivot`:

```json
"anchors": { "head": { "x": 12, "y": 4 }, "hand": { "x": 17, "y": 13 } }
```

Head and held-item sprites have their own pivot that lands on the anchor.

### 5. Client Data Structures (`src/game_client/render/appearance/`)

```cpp
enum class OutfitId : std::uint8_t { HideWrap, HideTunic, WovenTunic, Apron, Robe, Count };
enum class HeadId : std::uint8_t { BareShort, BareLong, BareBraided, Hood, FurCap, Count };
enum class HeldItemId : std::uint8_t { None, Spear, Basket, DiggingStick, Torch, Count };

/// Everything needed to draw one person; derived, never stored in sim_core.
struct PersonLook {
    OutfitId outfit{OutfitId::HideWrap};
    HeadId head{HeadId::BareShort};
    HeldItemId held{HeldItemId::None};
    PaletteSelect palette{};
};

/// Atlas regions and per-frame anchors, loaded once from frames.json (or built
/// procedurally, see Slice 2).
class SpriteAtlas final { /* frame lookup by (layer id, animation, frame index) */ };
```

`PersonLook` is computed in `VisualTracker::sync()` (once per sim tick, alongside today's
appearance) and cached per person, so a frame does no appearance work beyond reading it.

### 6. How a Look Is Chosen

All deterministic, all client-side:

| Field | Today (placeholder) | Later |
| :--- | :--- | :--- |
| `skin_row`, `hair_row`, head hair style | Hash of `PersonId` + `BiologicalSex` (as `person_appearance` does now) | Unchanged; later from inherited lineage traits |
| `outfit` | One or two Stone Age outfits, chosen from `PersonId` | From era + occupation + culture |
| `garment_row` | From `CognitiveType` (replaces `tunic_color_for_type`) | From culture dye preferences and era dye unlocks |
| `trim_row` | Band or settlement `color_index` | Plus polity colors |
| `held` | From `ActionId` (as today) | Plus era tool tier (stone → bronze → iron) |
| head covering | None | Rank, role, climate, armor |

If clothing later matters to the simulation (warmth in `world_and_ecology.md`, armor in
`combat_and_warfare.md`), `sim_core` gets a `std::uint8_t` garment-tier column in
`PersonStorage`. The client reads it to pick `outfit`. The simulation never stores colors or
sprite IDs.

### 7. Backend Additions (`IRenderBackend`)

```cpp
struct ShaderHandle {
    std::uint32_t id{0u};
    [[nodiscard]] constexpr bool is_valid() const noexcept { return id != 0u; }
};

virtual void draw_texture_region(TextureHandle texture, Rectf src, Rectf dst, bool flip_x,
                                 ColorRgba vertex_color) = 0;

[[nodiscard]] virtual ShaderHandle create_palette_shader(TextureHandle palette) = 0;
virtual void destroy_shader(ShaderHandle shader) = 0;
virtual void begin_shader(ShaderHandle shader) = 0;
virtual void end_shader() = 0;
```

Raylib implements these with `DrawTexturePro`, `LoadShaderFromMemory`, `BeginShaderMode`, and
`EndShaderMode`. The shader source lives in the Raylib backend. An SDL3 backend would provide
its own. No Raylib types appear outside `RaylibRenderBackend`.

### 8. Batching Rules

Raylib starts a new draw call whenever the texture or shader changes. To keep people in one
batch:

- Sprite people, heads, and held items all come from **one atlas**.
- Selection rings, group-highlight glows, and status icons are drawn in a **separate pass**
  after the sorted sprite scene, not interleaved with it.
- **Known gap:** the Micro scene is depth-sorted, and structures (huts, hearths) are still
  primitives. Each time the sorted order switches between a primitive and a sprite, the batch
  breaks. Measure this first. If it costs too much, move structures into the same atlas
  (they can use the palette too: thatch, timber, and stone ramps).

### 9. Pixel Scale & Filtering

- Atlas and palette textures use point (nearest) sampling. Filtering would blend palette
  indices into nonsense colors.
- Camera zoom is continuous, so pixel art scales by non-integer amounts and can shimmer.
  Accept it in the first pass. If it looks bad, snap sprite positions to whole screen pixels.
- **Open decision: sprite size.** At about 15 px tall, the garment is about 6 × 7 pixels:
  enough for silhouette and color, not detail. Growing people to 24–32 px makes outfits
  readable but crowds tiles. Decide before commissioning or generating final art.

## Connections to Other Systems
- **Director & UI ([director_and_ui.md](director_and_ui.md)):** replaces Micro person drawing.
  Meso silhouettes and Macro markers stay primitives at first; a smaller Meso sprite can follow.
- **Era Progression ([era_progression.md](era_progression.md)):** era gates outfits, dyes, and
  tool tiers.
- **Culture ([culture.md](culture.md)):** dye preferences and identity markers (sashes,
  headwear) become visible, so players can see cultural borders and syncretism.
- **Territory ([territory.md](territory.md)):** trim color shows a person's settlement or
  polity, which makes contested frontiers readable at close zoom.
- **Combat ([combat_and_warfare.md](combat_and_warfare.md)):** armor and weapons map to outfit,
  head, and held-item IDs.
- **World & Ecology ([world_and_ecology.md](world_and_ecology.md)):** climate can drive warmer
  outfits and head coverings.
- **Notoriety ([notoriety_and_reputation.md](notoriety_and_reputation.md)):** leaders and
  notables can get distinct headwear or trim.

## Implementation Checklist

- [ ] **Slice 1: Backend.** `draw_texture_region`, `ShaderHandle`, palette shader create,
  begin, end, and destroy in `IRenderBackend` and `RaylibRenderBackend`.
  *Tests:* the build boundary check still passes (no Raylib headers outside the backend).
  Manual: a test quad draws a palette-mapped sprite with the expected colors.
- [ ] **Slice 2: Procedural placeholder atlas.** Build a small indexed atlas in C++ at startup
  (1–2 outfits, 3 heads, spear and basket, idle plus 2 walk frames) with per-frame anchors.
  This proves the pipeline before any real art exists.
  *Tests:* every frame's anchors fall inside its rectangle; every non-transparent pixel holds
  a valid index.
- [ ] **Slice 3: Palette texture and `PersonLook`.** Build palette rows from the existing color
  tables; compute and cache `PersonLook` in `VisualTracker::sync()`.
  *Tests:* the same `PersonId` always yields the same `PersonLook`; every `PaletteSelect` row
  falls inside its group's range.
- [ ] **Slice 4: Swap Micro drawing.** `draw_person_sprite` draws body, head, and held item
  from the atlas at `EntityDetail::Sprite` in Micro; selection and highlight move to an
  overlay pass.
  *Measure:* draw calls per frame and frame time at a crowded Micro view, before and after.
- [ ] **Slice 5: Art pipeline.** Extend `extract_sprites.py` (or a sibling script) to convert
  colored art into palette indices and write `anchors` into `frames.json`. Load the real
  atlas from disk; keep the procedural atlas as a fallback.
  *Tests:* the loader rejects a frame whose anchors are missing or out of bounds.
- [ ] **Slice 6: First art pass.** ~10 outfits, ~12 heads, ~12 held items in the chosen size.
- [ ] **Later:** era/occupation/culture-driven look selection once those exist in `sim_core`;
  more facing directions; structures on the palette atlas; a small Meso sprite.

## Brainstorm Notes
- **Making art with AI image tools:** generate *whole outfits per body type*, never separate
  garments, then convert to indices with the Slice 5 script. Separate pieces will not line up
  across frames.
- **Upgrade path for heavy animation:** a low-poly Blender rig with an isometric
  orthographic camera can render every outfit, direction, and frame perfectly aligned, and
  can write the palette-index pass directly. Worth it only if the game needs many frames
  across all 13 eras; it requires 3D modeling work.
- **Rejected: layered paper-doll clothing** (base body + shirt + pants + coat). It multiplies
  art by every frame and direction and causes clipping at sleeves and collars.
- **Rejected: baking each outfit combination into a cache.** With per-person palettes almost
  every person is unique, so the cache would keep thrashing. The palette shader makes it
  unnecessary.
- **Rejected: per-person shader uniforms.** Changing a uniform forces a new draw call, so this
  costs one draw call per person.
- Wear and status: a "ragged" dye row for the destitute, a "mourning" trim row, blood or mud
  as a fixed-material swap.
- Seasonal palettes: shift dye rows slightly in winter (faded, darker) for free visual life.
- The `tools/graphics_demo` deferred lighting pipeline would need normal and height maps per
  sprite. Keep it out of scope until the core look works.

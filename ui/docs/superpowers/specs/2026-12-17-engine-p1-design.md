# Engine integration P1

## Intent and constraints

Reduce the amount of editor code each engine writes. Keep the P0 setup working,
including headless consumers. The engine owns its world, window, GPU, submission
and synchronization. Keep Lua, ImGui and Vulkan optional and out of core.
Preserve the frame_time palette, visible input backgrounds, keyboard navigation,
per-entity drafts, shared sidebar and live Neovim splits.

## Approaches

The user chose hybrid history. Engines without a command stack get local
Inspector history; engines with one can include Inspector edits alongside other
world commands. A host-only approach would require every consumer to build its
own stack before the first undo. Two simultaneous stacks would disagree on order.

The following details are proposed implementation choices.

## History

One successful nonempty Apply or `:w` makes one undo step across all changed
fields, keyed by stable entity ID and field paths. `u` still discards a draft.
`:Undo` and `:Redo` use a shared scene history across selections, independent of
Neovim text undo. Local history stores before and accepted after values, bounded
to 100 steps. Replay validates entity, types, writable paths, expected current
values and absence of a draft on that entity, then uses the same atomic apply
callback without recording another step. Failures keep stacks and drafts intact.
New edits clear redo. Reset on scene binding replacement; require stable IDs
without reuse within a binding. Missing objects must describe as empty.

With host history, the existing apply callback records the host command.
Supply undo and redo together; dispatch exclusively to them, refresh the scene
on success and clear local stacks on switching providers. The host handles
conflicts and command lifetime. Expose command results through existing feedback.

## Inspector

Extend existing fields with integers, bounded numbers, enums, vectors of two to
four floats, RGBA and quaternion values. Represent asset and entity references
by stable IDs with host-provided choices. Support ordered lists of scalar values
and a custom ImGui field callback editing a draft value. Keep host math types,
reflection and asset discovery outside the library. Use standard C++ values
with equality and copy semantics. Validate metadata and values before apply.
Preserve string, float and bool initializers. Show groups, units, read-only
state, selection and dirty markers. Built-in editors support keyboard use.
Custom callbacks own their widget navigation and honor read-only state.

## Declarative layouts

Provide one C++ layout description and an optional `vk.workspace` Lua binding
using the same validation. Declare a shared ordered sidebar with initial tab
and width in cells, and named pages with center buffer type and optional right
buffer type and width. Keep Editor as the live text page. Allow GameView and
additional host pages. Resolve registered factories lazily. Reject malformed
layouts, duplicate names and invalid widths before mutating state. Unavailable
factories report an error when opened without losing the active page. Apply
at startup before layout restore. Reapplying identical declarations is safe;
reject destructive changes to live pages. Saved layout overrides initial sizes
where already persisted. Leave arbitrary split graphs and live migrations out.

## Vulkan textures

Provide a move-only registration for a borrowed image view and optional sampler.
Replacement registers the new view first and retires the old ID. Release and
destruction enqueue retirement. Track frame slots referencing each registration
across all draw targets in prepare. Reclaim descriptors only after all those
slots complete; allow explicit completion after the host waits for a fence,
including when minimized. Offer a completion callback for the host to release
its image resources. No extra device-wide wait on replacement. Drain after safe
renderer shutdown. Registrations must die before their renderer. Use one render
thread; replace between frames, after prior lists have been prepared. Preserve
manual add/remove for existing consumers. No automatic barriers or GPU allocation
for host render targets.

## Verification and builder decisions

Test public interfaces for successful and rejected edits, history ordering and
provider switches, equivalent C++ and Lua layouts, invalid declarations, and
multi-slot texture retirement. Exercise the new paths in the sandbox, document
ownership and examples, run the external minimal consumer and Korin smoke test.
Builder chooses concrete names, internal storage, test fixtures and sample data.

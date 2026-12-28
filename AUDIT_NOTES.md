# ArcWM Fork Audit Report

## Repository Overview
- **Project**: `arcwm` 0.1.4, stripped-down fork of MangoWM 0.19.22.
- **Languages/Build**: C, Meson/Ninja, Wayland, `wlroots-0.20`, `scenefx-0.5`, `xkbcommon`, `libinput`, `cJSON`, `PCRE2`, `pangocairo`.
- **Binaries**: `arcwm` (compositor, all `src/**/*.c` auto-globbed by Meson), `arctl` (IPC client), `arcwmnag` (layer-shell error/notification client).
- **Audit Scope**: Complete audit of all source, header, build, and asset files in the current working tree.

## Audit Status
- **Complete**:
  - `src/config/*`, `include/arcwm/config/*`
  - `src/main.c`, `src/common/*`, `include/arcwm/common/*`
  - `src/manage/*`, `include/arcwm/manage/*`
  - `src/input/*`, `include/arcwm/input/*`
  - `src/ipc/*`, `include/arcwm/ipc/*`
  - `src/dispatch/*`, `include/arcwm/dispatch/*`
  - `src/layout/*`, `include/arcwm/layout/*`
  - `src/animation/*`, `include/arcwm/animation/*`
  - `src/draw/*`, `include/arcwm/draw/*`
  - `src/ext-protocol/*`, `include/arcwm/ext-protocol/*`
  - `arctl/arctl.c`, `arcwmnag/arcwmnag.c`, `meson.build`, `meson_options.txt`, `protocols/meson.build`, `assets/*`, `include/arcwm/data/static_keymap.h`

---

## 1. Critical & High-Priority Bugs

1. **Working tree does not compile — removed `Config`, `ConfigWinRule`, and `Pertag` fields are still referenced**
   - `src/manage/client.c:1592-1593, 1726-1732`: `r->scroller_proportion`, `r->scroller_proportion_single` (removed from `ConfigWinRule` in `include/arcwm/config/parse.h`)
   - `src/manage/client.c:2182`: `config.scroller_default_proportion`
   - `src/manage/client.c:3494-3495, 3534-3535, 3930-3931`: `config.group_bar_height`
   - `src/manage/client.c:3934-3936`: `config.tab_bar_height`
   - `src/manage/client.c:4090, 4092, 4156, 4164-4165`: `config.groupbardata`, `config.group_bar_button_color`, `config.group_bar_close_button_enable`, `config.group_bar_button_size`, `config.group_bar_button_margin`
   - `src/manage/monitor.c:820-821`: `config.default_nmaster`, `config.default_mfact`
   - `src/input/pointer.c:1246`: `config.edge_scroller_pointer_focus`
   - `src/layout/arrange.c:125, 145`: `m->pertag->tab_state` (removed from `struct Pertag` in `include/arcwm/manage/monitor.h:93-110`)
   - **Fix**: Remove the remaining scroller, master/stack, group-bar, and tab-bar code paths referencing these removed fields.

2. **`client_set_tiled()` type-confuses X11 clients as XDG toplevels (UB / crash)**
   - `src/manage/client.c:727-759`, `include/arcwm/manage/client.h:91-94`
   - **Detail**: The X11 branch returns early only when `client_is_x11(c) && c->force_fakemaximize`. Because `c->force_fakemaximize` defaults to `0` (`client.c:1519, 2214`), any non-fake-maximized X11 client falls through to `c->surface.xdg->toplevel`, reading the `wlr_xwayland_surface *` union member as `struct wlr_xdg_surface *`. Triggered unconditionally via `client_sync_tiled_hint()`.
   - **Fix**: Return immediately for all `client_is_x11(c)` clients after handling `force_fakemaximize`.

3. **Global-keypress forwarding passes `NULL` surface to `wlr_seat_keyboard_enter()` (NULL dereference / crash)**
   - `src/input/keyboard.c:210-269, 704-706, 755-765`, `src/input/seat.c:77-84`
   - **Detail**: `handle_keyboard_key()` enables `pass` when `!last_surface` (`keyboard.c:756`) and calls `keyboard_process_global_keypress(NULL, ...)`. On a `window_rule` `global_key_binding` match, it focuses `client_surface(c)` (without checking non-NULL or mapped) and then calls `arcwm_seat_keyboard_enter(server.seat, last_surface, ...)` with `last_surface == NULL`, crashing in `wlr_seat_keyboard_enter()`. Also: `group->keysyms` is left stale when `nsyms == 0` (`:704-706`), `server.session_locked` is not checked (`:762-764`), and matching is case-sensitive without `CLEANMASK()` (`:235, 240`).
   - **Fix**: Call `arcwm_seat_keyboard_notify_clear_focus()` when `last_surface == NULL`; verify `client_surface(c)` is non-NULL and mapped; skip when `server.session_locked` or `nsyms == 0`; normalize modifiers with `CLEANMASK()` and keysym case.

4. **`client_move_to_monitor()` dereferences `NULL` pointers in dead `SCROLLER` branch**
   - `src/manage/client.c:3808, 3819-3830`
   - **Detail**: `Client *head = NULL; wl_list_safe_reinsert_prev(&head->link, &c->link);` and `Client *tail = NULL; wl_list_safe_reinsert_next(&tail->link, &c->link);` unconditionally dereference `NULL` if reached. `dst_mon->pertag->ltidxs[...]` (`:3808`) is also unguarded.
   - **Fix**: Remove the dead `SCROLLER` / `VERTICAL_SCROLLER` branches and guard `dst_mon->pertag` and `layout`.

5. **Session-lock destruction without unlock leaves compositor permanently locked with no lock UI**
   - `src/manage/misc.c:417-441, 483-486`
   - **Detail**: `handle_session_lock_destroy()` calls `session_lock_cleanup(lock, 0)`, which sets `server.session_locked = 1`, destroys `lock->scene`, clears `server.current_lock = NULL`, and returns early (`:433-434`). `server.session_locked` remains `1` and `server.locked_bg` remains enabled forever with no lock surfaces and cleared focus, permanently blocking `client_focus()`, `layer_focus()`, and pointer grabs.
   - **Fix**: Handle unexpected lock-client destruction cleanly according to ext-session-lock policy (do not leave `session_locked == 1` with `current_lock == NULL` and no recovery path), guard `server.locked_bg`, and clean up per-monitor lock listeners.

6. **Failed config parse destroys active config and applies partial defaults on startup and live reload**
   - `src/main.c:450`, `src/config/reapply.c:329`, `src/config/load.c:275-320`, `src/config/option_defs.c`
   - **Detail**: `setup()` and `reload_config()` ignore `parse_config()`'s return value. `parse_config()` calls `free_config()`, zeros `config`, and applies defaults before parsing, while rule parsers increment `*_count` even on `parse_error`. A syntax or unknown-key error during live editing resets the running configuration to defaults plus partial rules.
   - **Fix**: Parse into a staging `Config` struct and commit/free the old config only if parsing succeeds.

7. **Keybinding execution UAF and argument corruption via `setoption`**
   - `src/input/keyboard.c:651-656`, `src/dispatch/bind.c` (`setoption`)
   - **Detail**: `keyboard_check_keybinding()` calls `k->func(&k->arg)` and then reads `k->isallowconflict` unless `func` returned non-zero. `setoption()` returns `0` and calls `parse_option()`, which can `realloc(config.key_bindings, ...)` (e.g. `setoption,bind,...`), invalidating `k` and causing a UAF on `k->isallowconflict`. `parse_option()` also mutates `value` in place with `strtok()`, truncating `k->arg.v2` after the first keybind invocation.
   - **Fix**: Make `setoption()` return `1` (or stop loop traversal after `setoption`) and pass a `strdup()` copy of `arg->v2` to `parse_option()`.

---

## 2. Medium & Low-Priority Bugs / Edge Cases

### Medium Priority
1. **`ISSCROLLTILED()` stripped macro still matches all tiled/maximized/fullscreen windows (`include/arcwm/manage/client.h:48-53`)**
   - `src/animation/client.c` (`client_is_ignore_output_clip`, `clip_to_hide`), `src/manage/client.c:981-983` (`check_hit_no_border`)
   - **Detail**: `ISSCROLLTILED` no longer checks layout, so it is `true` for every non-floating, non-minimized window. This enables scroller offscreen-clipping paths for all tiled windows and makes `no_border_when_single` strip borders on a single tiled window even when floating windows are visible (`visible_fake_tiling_clients == 1`, `visible_clients > 1`).
   - **Fix**: Remove `ISSCROLLTILED` / `ISFAKETILED` and update `client_is_ignore_output_clip()` and `check_hit_no_border()` for dwindle-only logic.

2. **`arcwm_scene_buffer_set_geometry()` mutates scene buffer fields directly before/without wlroots setters**
   - `src/common/scene_node.c:65-111` (called from `src/animation/client.c` `wayland_buffer_apply_scale()`)
   - **Detail**: When `enabled_changed` is true or `position_changed` co-occurs with `size_changed`/`source_changed`, `x/y/src_box/dst_width/dst_height` are written directly without calling the corresponding `wlr_scene_*` setters, omitting damage on the previous bounding box and risking pixel trails. Also accesses `WLR_PRIVATE` fields (`scene_node.c:130-131`, `monitor.c:423`, `animation/client.c`, `animation/common.c`).
   - **Fix**: Use the standard `wlr_scene_node_set_*` and `wlr_scene_buffer_set_*` APIs whenever those properties change.

3. **`layer_animation_next_tick()` dereferences `NULL` `l->blur` after changing layer to top/overlay**
   - `src/animation/layer.c` (`layer_animation_next_tick`), `src/manage/layer.c:250-262, 350-361`
   - **Detail**: `handle_layer_surface_map()` only creates `l->blur` for non-bottom/non-background layers. If a surface later commits a layer change to `TOP` or `OVERLAY`, `l->blur` stays `NULL` and `layer_animation_next_tick()` calls `wlr_scene_blur_set_strength(l->blur, ...)` / `wlr_scene_blur_set_alpha(l->blur, ...)` when `config.blur && config.animation_fade_in`. Also divides by `l->current.width`/`height` without checking `> 0`.
   - **Fix**: Guard `if (l->blur)` in the fade-in block (or create/destroy blur and shadow on layer change) and check `l->current.width > 0 && l->current.height > 0`.

4. **Layer surface remap leaks/recreates `shield` and `blur` scene nodes**
   - `src/manage/layer.c:242-262, 591-616`
   - **Detail**: `handle_layer_surface_map()` allocates `l->shield` and `l->blur` on every map, while `handle_layer_surface_unmap()` only destroys `l->shadow`. Scene node creations (`shield`, `shadow`, `blur`, `scene_layer`) and `l->mon` (`:292, 576`) lack NULL checks.
   - **Fix**: Destroy `l->shield` and `l->blur` on unmap (or reuse them) and guard all allocations and `l->mon`.

5. **Popup destroy unconditionally focuses selected client under session lock or exclusive layer focus**
   - `src/manage/layer.c:453-474`
   - **Detail**: `handle_popup_destroy()` calls `client_focus(server.selected_monitor->sel, ...)` without checking `server.session_locked` or `server.exclusive_focus`. `handle_popup_commit()` (`:469-474`) also dereferences `wlr_xdg_popup_try_from_wlr_surface(surface)` without a NULL check.
   - **Fix**: Skip client focus restoration when `server.session_locked || server.exclusive_focus`; NULL-check `wlr_popup`.

6. **Releasing a move/resize grab while session-locked leaves `server.grab_client` and drag card state stale**
   - `src/input/pointer.c:1039-1041, 1544-1550`
   - **Detail**: Under `server.session_locked`, button release skips `pointer_end_grab_client()` and sets `server.cursor_mode = CurNormal`, leaving `server.grab_client`, `grab_button`, `drag_card_tree`, and saved fullscreen/maximize flags active until client unmap.
   - **Fix**: Clean up drag card and grab state on release even when session-locked without changing focus.

7. **Drag-to-tile placement can mismatch monitor/tag indices and re-tiles unconditionally**
   - `src/manage/drag_drop.c:517-563`
   - **Detail**: `client_drag_place_tile_on()` reads `closest`'s layout via `get_client_tag_idx(closest)` and then calls `dwindle_insert(&c->mon->pertag->dwindle_root[tag], ...)` using `tag = get_client_tag_idx(c)` without verifying `c->mon == closest->mon`, `pertag`, or `layout`. Also calls `client_set_floating(c, 0, false)` at `:563` even when `closest == NULL`.
   - **Fix**: Guard `pertag`/`layout`, ensure target monitor/tag consistency, and only clear floating when placement succeeds (if intended).

8. **Throttle pacing caps FPS near ~250 fps and forgets locked commits on surface destroy**
   - `src/manage/throttle.c:19, 55-56, 72-132, 168`
   - **Detail**: `TICK_MS = 4` releases at most one held frame per surface every 4 ms (~250 fps ceiling despite `MAX_FPS_CLAMP = 1000`); hitting `MAX_HELD` flushes all frames at once without holding the new commit; `throttle_handle_destroy()` frees `p` without unlocking `p->count` cached commits; `wl_event_loop_add_timer` failure freezes `max_fps` clients indefinitely.
   - **Fix**: Arm the timer for the next due release deadline (down to 1 ms), unlock cached commits in `forget()` / destroy if needed, and handle timer allocation failure.

9. **`xwayland_primary_close()` clears `applied_name`, defeating caching and forcing reconnects on every layout change**
   - `src/manage/xwayland_primary.c:61-76, 144-164, 181-249, 317-319`
   - **Detail**: `xwayland_primary_apply()` sets `applied_name` and immediately calls `xwayland_primary_close()`, which clears `applied_name[0] = '\0'`. `xwayland_primary_ready()` also executes blocking `xcb_randr_get_*_reply()` calls inside the Wayland event loop callback.
   - **Fix**: Preserve `applied_name` across normal close after a successful RandR primary update, clearing it only on disconnect/error/display change.

10. **Text-input leaks on seat mismatch and unchecked `focused_surface->data` dereference**
    - `src/ext-protocol/text-input.c` (`handle_new_text_input`, `update_popup_position`, `arcwm_im_relay_create`, `handle_input_method_new_popup_surface`)
    - **Detail**: `handle_new_text_input()` allocates `text_input` before checking `server.seat != wlr_text_input->seat`, leaking on mismatch. `update_popup_position()` casts `tree = relay->focused_surface->data` and calls `wlr_scene_node_coords(&tree->node, ...)` without checking `tree != NULL` (NULL before map/commit, dangling after `handle_client_unmap()` destroys `c->scene->node` without clearing `surface->data`). `relay->popup_tree` is created on `&server.scene->tree` and raised, while IM popups live in `server.layers[LyrIMPopup]`.
    - **Fix**: Check seat before `ecalloc`, guard `tree != NULL` (and clear `client_surface(c)->data = NULL` on unmap), and remove/fix unused `relay->popup_tree`.

11. **`zoom()` has no effect in dwindle-only ArcWM**
    - `src/dispatch/bind.c` (`zoom`)
    - **Detail**: `zoom()` only moves the client to the front of `server.clients` and calls `arrange()`. Because `dwindle()` (`src/layout/dwindle.c:588-591`) retains the existing `DwindleNode` tree when all visible tiled clients are already leaves, changing `server.clients` order does not change layout geometry.
    - **Fix**: Swap the client with the first leaf in `dwindle_root` via `dwindle_swap_clients()`, or remove `zoom`.

12. **Transient children do not inherit parent tags when no window rule matches; multiple rules can overwrite tags**
    - `src/manage/client.c:1671-1774`
    - **Detail**: `parent->tags` is only assigned to `newtags` inside the rule-match loop (`:1711-1716`), so transient windows with no matching rule get `newtags == 0` and fall back to the monitor's current tag. A later matching rule without `tags` also overwrites previously accumulated `newtags` with `parent->tags`.
    - **Fix**: Initialize `newtags = parent ? parent->tags : 0` before the rule loop and OR `r->tags` inside the loop.

13. **Client / session-lock / capture lifecycle gaps**
    - `src/manage/client.c:2569-2579`: `handle_client_unmap()` skips disabled monitors when clearing `m->sel` / `m->prevsel`.
    - `src/manage/client.c:2671`: `handle_client_unmap()` destroys `&c->scene->node` without NULLing `c->scene` or `client_surface(c)->data`.
    - `src/manage/client.c:2678-2712`: `handle_client_destroy()` does not remove X11 `c->commmitx11` or `c->set_geometry` listeners if destroyed without unmapping.
    - `src/manage/client.c:2800-2808, 4553`: `handle_client_activation_request()` and `handle_xwayland_surface_request_activate()` dereference `server.selected_monitor` and `c->mon` without NULL checks.
    - `src/manage/misc.c:397-415`: `handle_session_lock_new_surface()` overwrites `m->lock_surface` without detaching a previous lock surface's listeners or checking `lock_surface->output->data` / `scene_tree`.
    - `src/manage/misc.c:514-537`: `handle_new_foreign_toplevel_capture_request()` returns without calling `*_request_reject()` when denying capture.
    - **Fix**: Clear `m->sel`/`prevsel` across all monitors, NULL `c->scene` and `surface->data` on unmap, guard monitors/surfaces, clean up existing `m->lock_surface`, and reject denied capture requests.

14. **`output_manager_apply_or_test()` mutates monitor state during `test` and applies non-atomically**
    - `src/manage/monitor.c:1231-1296`
    - **Detail**: When `test != 0`, clears `m->only_sleep`, mutates `m->vrr_enable_failed` / `m->is_vrr_enabling`, and calls `handle_output_layout_change()`. When applying, commits each head sequentially without rollback on later failure.
    - **Fix**: Keep `test` completely side-effect-free and avoid `handle_output_layout_change()` on test.

15. **Stale `server.child_pid` and async-signal-unsafe signal handler**
    - `src/main.c:158-163, 237-239, 392`
    - **Detail**: `handle_signal(SIGCHLD)` reaps all children via `waitpid(-1, ...)` without clearing `server.child_pid`, so `cleanup()` can later `kill(-server.child_pid, SIGTERM)` a reused PID. `handle_signal` also invokes `quit(NULL)` (`wl_display_terminate`) directly from signal context.
    - **Fix**: Track reaped PIDs and clear `server.child_pid = -1`; use `wl_event_loop_add_signal()` for `SIGINT`/`SIGTERM`.

16. **`change_vt()` dereferences `NULL` `server.session` when running nested or headless**
    - `src/dispatch/bind.c` (`change_vt`)
    - **Detail**: Calls `wlr_session_change_vt(server.session, arg->ui)` without checking `server.session != NULL` (unlike `src/manage/monitor.c:1376`).
    - **Fix**: Guard `if (!server.session) return 0;`.

17. **`keyboard_check_keybinding()` conflict + `ispassapply` swallows key release for passed press**
    - `src/input/keyboard.c:597-600, 642-656, 731-735`
    - **Detail**: A `!ispassapply && isallowconflict` match marks `keycode` in `bound_keycodes`, then a second `ispassapply` match sets `handled = 0` so the press reaches the client while the release is swallowed. Also checks shortcut inhibitors even when `is_locked` is true.
    - **Fix**: Only mark `bound_keycodes` if final `handled != 0`, and ignore shortcut inhibitors when `is_locked` is true.

18. **Confined pointer constraints on layer surfaces are ignored; `confine_pointer` rule fights move/resize drags**
    - `src/input/pointer.c:328-348, 1139, 1157-1177`
    - **Detail**: `pointer_confine_client()` returns `NULL` for layer-shell constraints, skipping `if (cc)` confinement at `:1139`. Meanwhile, `confine_pointer` rule clamping runs outside the `cursor_mode != CurResize/CurMove` guard.
    - **Fix**: Skip `confine_pointer` rule clamping during `CurMove`/`CurResize` and support layer surface confinement bounds.

---

### Low Priority
- **`shadows_blur` integer clamp**: `src/config/option_defs.c` `override_config()` uses `CLAMP_INT(config.shadows_blur, 0, 100)` on a `float` parsed via `atof`. Use `CLAMP_FLOAT`.
- **Config parser edge cases**: `parse_color("")` returns `0` (`value_parse.c:281-287`); `parse_mod("Super+Bogus")` drops bogus tokens if one valid token matched (`binding_parse.c:139-210`); `option_defs.c` uses `strncmp` prefix matching for `env`, `exec_once`, `source`, `mousebind`, `axisbind`, `switchbind` and leaks window-rule strings on `global_key_binding` error; `load.c:111-125` appends `file_paths` before `fopen` and skips `realloc` check; `reapply.c:196-214` calls `wlr_scene_set_blur_data()` inside a per-monitor loop.
- **Unchecked allocations / event sources**: `monitor.c:761, 802` (`m->pertag` unchecked before `cleanup_monitor_dwindle` deref); `client.c:2280-2388`; `pointer.c:578-586, 1401-1403`; `keyboard.c:114-115, 307-310, 391, 523, 541, 961` (plus `rate > 1000` makes `1000 / rate == 0`); `device.c:92-94`; `switch.c:41-42, 51-52`; `ipc.c:391-394, 410, 436, 461, 902, 1055-1056, 1190+`; `dwindle.c` (`dwindle_new_leaf`, `dwindle_insert`); `text-input.c` (`handle_input_method_new_popup_surface`).
- **Double `close(ipc_socket_fd)` on error**: `src/ipc/ipc.c:1403, 1411, 1420, 1426` close `ipc_socket_fd` without setting `-1`, causing `ipc_cleanup()` (`:540-541`) to close it again.
- **Unguarded `selected_monitor` / `pertag` / `surface` / `scene` dereferences**: `monitor.c:85-103, 1501-1513`; `client.c:116-149, 1339-1342, 1600-1608, 1645-1654, 2864, 3344-3347, 4393, 4734-4762`; `pointer.c:190, 705, 1059, 1070, 1184`; `keyboard.c:59, 837-838, 901`; `ipc.c:134-135, 662-665`; `bind.c` (`dwindle_set_split_direction`, `dwindle_toggle_current_split`, `move_client`, `tag_silent` allowing `tags = 0`, `toggle_tag` treating `TAG0_MASK`/`INT_MIN` as all normal tags, `load_config_file`/`set_key_mode` `arg->v`).
- **Unsigned subtraction underflow**: `src/manage/client.c:932-961` (`(uint32_t)c->geom.width - 2 * c->bw < min_w`).
- **Absolute pointer motion converted to relative delta**: `src/input/pointer.c:766-775` passes delta + device to `wlr_cursor_move()`.
- **Monitor move geometry/oldmonname quirks**: `src/manage/client.c:3276-3295` updates `c->geom` after `resize()` and passes new `m` to `client_update_oldmonname_record()`; `client_swap_monitors_and_tags()` (`:3901-3908`) leaves `m->sel` and `foreign_toplevel` outputs stale.
- **Unescaped JSON output name & read side-effect**: `src/manage/gaming.c:97-124`.
- **Dead Escape keybind in `arcwmnag`**: `arcwmnag/arcwmnag.c:499, 557` sets `KEYBOARD_INTERACTIVITY_NONE` while listening for `key == 1`; `nag_truncate_lines` assumes monospace width.
- **`client_set_finish_geometry()` ordering**: `src/animation/client.c` positions `c->scene->node` using `c->pending` before `c->pending = c->geom`.
- **Out-of-bounds `tags[-1]` if `tag == 0`**: `src/ext-protocol/ext-workspace.c` (`get_name_from_tag`).
- **Dangling `node->data` on OOM**: `src/common/scene_node.c:23-36`.
- **`timespec_to_ms()` 32-bit wrap (~49.7 days)**: `src/common/util.c:117-119`.

---

## 3. Dead or Unused Configuration Entries

- **`device_rule` option `map_focus_monitor`** (`src/config/option_defs.c:1204-1205`, `include/arcwm/config/parse.h:280`): Parsed and clamped, never read anywhere.
- **`ConfigWinRule.passmod` & `ConfigWinRule.keysym`** (`include/arcwm/config/parse.h:192-193`): Unused fields, never read or written.
- **`Config.capslock`** (`parse.h:471`, `src/config/option_defs.c`, `src/input/keyboard.c:503`): Read at startup, but has no TOML option in `parse_option()`.
- **`Config.log_level`** (`parse.h:470`): No TOML option in `parse_option()` (CLI `-d` only).
- **Broken example in `assets/config.toml:194`**: Commented example uses `appid = "steam"`, whereas `src/config/option_defs.c:965` expects `app_id`.

---

## 4. Dead & Redundant Code

- **Unused functions / declarations**:
  - `src/common/log.c:9-12` / `include/arcwm/common/log.h:9`: `arcwm_log_init()`
  - `src/main.c:120, 260`: `handle_quit_signal()`
  - `src/manage/misc.c:179-249` / `include/arcwm/manage/misc.h:10-12`: `get_layout_abbr()`, `client_at_point()`, `layer_ignores_focus()`, `layout_mappings[]`, and `include/arcwm/data/static_keymap.h`
  - `src/manage/client.c:990-1004, 1089-1110, 3460-3462, 4069-4075`: `client_find_terminal()`, `center_tiled_select()`, `client_set_fake_fullscreen()`, `client_wants_group_bar()`, `client_add_group_bar()`
  - `src/draw/text-node.c` / `include/arcwm/draw/text-node.h`: `arcwm_bar_decoration_*` subsystem (unreachable with group/tab bars stubbed; only `arcwm_text_global_finish()` is called)
  - `src/dispatch/bind.c` / `include/arcwm/dispatch/bind.h`: `switcher()` (declared, undefined); `reset_gaps()`, `increase_inner_gap()`, `increase_outer_gap()`, `increase_inner_horizontal_gap()`, `increase_inner_vertical_gap()`, `increase_outer_horizontal_gap()`, `increase_outer_vertical_gap()` (0 callers); `center_window()` dead scroller block after `return 0;`
  - `src/input/seat.c:104-108` / `include/arcwm/input/seat.h:48-49`: `arcwm_seat_keyboard_send_modifiers()`
  - `src/input/trackpad.c:29-39`: `trackpad_gesture_drag_active()`, `pointer_process_trackpad_axis()`, `pointer_process_swipe_end()`
  - `src/config/value_parse.c` / `include/arcwm/config/parse.h` / `internal.h`: `strip_quotes()`, `remove_comment()`, `sanitize_string()`, `starts_with_ignore_case()`, `parse_gesture_direction()`, `parse_overcircle_direction()`
  - `src/config/conflict_check.c:104`: `mod_to_string()`
  - `src/animation/common.c`: `find_animation_curve_for()`; `animation_curve_duration_ms()` ignores `curve`
  - `src/ext-protocol/ext-workspace.c`: `refresh_monitors_workspaces_status()`
  - `src/ext-protocol/foreign-toplevel.c`: `handle_foreign_minimize_request()` (empty body)
- **Dead / leftover struct fields, enums, macros, and build rules**:
  - `include/arcwm/common/types.h:24-44`: `TagScrollerState`, `ScrollerStackNode`, `WorkspaceOverviewScope`, `WorkspaceOverviewLayout`, `WorkspaceOverviewScrollDirection`
  - `include/arcwm/common/server.h:139, 144-146`: `scroller_focus_lock`, `swipe_fingers`, `swipe_dx`, `swipe_dy`
  - `include/arcwm/input/keyboard.h:14-16`: `ISMODEKEYCODE`
  - `include/arcwm/config/internal.h`: `ConfigFileFormat` enum (`CONFIG_FORMAT_CONF` / `TOML`)
  - `include/arcwm/layout/layout.h` & `scroll.h`: 13 removed layout enum entries and `scroll.h` structs
  - `include/arcwm/manage/monitor.h:64-72, 79-80, 103-109`: overview/scroller/hide fields (`ovbk_*`, `workspace_overview_scope`, `ov_normal_mode`, `ov_tab_layout`, `visible_scroll_tiling_clients`, `hide_clients`, `Pertag.scroller_*`)
  - `include/arcwm/manage/client.h`: `overview_*`, `fullscreen_backup_*`, `ov_card_*`, `scroller_*`, `tab_*`, `group_*`, `swallowdby`/`swallowing`/`isterm`/`no_swallow`, `isfakefullscreen`, `isminimized` (still serialized in `src/ipc/ipc.c:588-609`)
  - `include/arcwm/ext-protocol/ext-workspace.h`: unused `struct workspace.commit`
  - `src/manage/client.c:1365-1376`, `src/manage/drag_drop.c:279-284, 527-532`, `src/input/pointer.c:1102, 1238-1256`, `src/manage/monitor.c:1210-1211`
  - `meson.build:108-119, 135-156`: unused `arctl` wayland-scanner generators; `xdg-shell` generated and linked into `arcwmnag` unnecessarily
  - `arcwmnag/arcwmnag.c`: `nag_buffer.busy`, `nag_state.details`, `nag_state.edge`, unused `cairo_width` parameter in `nag_compute_layout()`

---

## 5. Performance & Architectural Cleanup Opportunities

1. **Finish removing stripped MangoWM features**: Removing `ISSCROLLTILED`, `ISFAKETILED`, `ISFULLSCREEN` overview macros, `group_bar`/`tab_bar`, `swallowing`, `isminimized`, `scroller_*`, and `src/draw/text-node.c` fixes the compile failures and eliminates dead branches across `client.c`, `monitor.c`, `pointer.c`, `arrange.c`, and `ipc.c`.
2. **Eliminate direct `WLR_PRIVATE` and scene-buffer field mutations**: Route all geometry/visibility updates in `arcwm_scene_buffer_set_geometry()` through wlroots setters and drop `WLR_PRIVATE` field accesses (`scene_node.c`, `monitor.c`, `animation/`).
3. **Avoid recompiling PCRE2 on every match**: `regex_match()` (`src/common/util.c:66-111`) compiles and frees a `pcre2_code` on every call; precompile rule regexes at config-load time and replace `^bind[...]*$` with direct string/flag parsing.
4. **Make `xwayland_primary` stateful and non-blocking**: Retain `applied_name` across closes so layout changes don't trigger full XCB reconnects/RandR scans, and avoid blocking `xcb_randr_*_reply()` calls in the main loop.
5. **Make config reloads transactional**: Parse into a staging `Config` struct and swap atomically so invalid edits never reset a working session to partial defaults.
6. **Tighten compiler warnings in `meson.build`**: Remove `-Wno-unused-function` and `-Wno-unused-result` (after fixing unchecked `wl_event_loop_add_fd`, `write`, `ftruncate`, and `realloc` calls) to catch dead code and error-handling gaps at compile time.
7. **Deduplicate `#include` blocks in `src/config/*.c`**: `option_defs.c`, `load.c`, `reapply.c`, and `cleanup.c` share large copy-pasted include lists.

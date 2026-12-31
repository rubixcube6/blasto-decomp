/* pathkern.c: the machine that runs the scripts: the script files and their sections, threads, their stacks and call frames, events, the
   arrays the scripts share, and the natives about them. */
#include "blasto.h"	/* the shared types and declarations */
#include <stdarg.h>	/* va_list, va_start */
#include <stdio.h>	/* sprintf */
#include <stdlib.h>	/* rand */
#include <string.h>	/* strcmp, strcpy, strncpy */
#include <libetc.h>	/* getScratchAddr */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */
#include "script_natives.h"	/* the functions a script can call */

/* The head of a script file and what it says of each section. */
typedef struct ScriptFileSection {
	int file_offset, file_size;
	char name[8];
	int exports_size;
	int code_size;
	int export_count;
} ScriptFileSection;

typedef struct ScriptFile {
	int pad_00[3];
	int section_count;
	int pad_10[4];
	ScriptFileSection sections[1];
} ScriptFile;

/* A position in a script: from here on it is one of the script file's common section, below it one of the section itself. */
#define COMMON_POSITION 1048576

/* An argument that is a position of the running script, counted from the script's start; one in the common section is left as it is. */
#define gp_script_position(n) \
    (gp_argument(n) < COMMON_POSITION ? gp_argument(n) - gp_thread->section->exports[gp_thread->export_index].position : gp_argument(n))

/* The functions a script can call, by their numbers, the lower 13 bits of an instruction; the number of every tenth stands in front of it. */
int (*script_natives[])(void) = {
	/* 0 */ gp_level_variable_set,
	gp_level_variable_get,
	gp_level_sound_volume_adjust_set,
	gp_level_sound_note_adjust_set,
	gp_level_sound_volume_adjust_get,
	gp_level_sound_note_adjust_get,
	gp_level_sound_voice_get,
	gp_level_sound_detach,
	gp_level_sound_attach,
	gp_object_free,
	/* 10 */ gp_faces_level_variable_set,
	gp_faces_level_variable_get,
	gp_faces_level_variable_clear,
	gp_faces_level_variable_declare,
	gp_faces_glow,
	gp_map_open,
	gp_faces_level_flag_clear,
	gp_faces_level_flag_set,
	gp_faces_sound_find,
	gp_faces_sound_place,
	/* 20 */ gp_faces_sound_stop,
	gp_faces_sound_start,
	gp_sound_play_at,
	gp_faces_texture_attach,
	gp_face_normal_get,
	gp_face_position_get,
	gp_faces_passable_set,
	gp_faces_centre_get,
	gp_faces_texture_set,
	gp_face_colour_get,
	/* 30 */ gp_faces_fade,
	gp_faces_tint,
	gp_shared_object_leave,
	gp_press_crush,
	gp_shot_light_step,
	gp_shadow_effect_spawn,
	gp_bindings_free_except_43,
	gp_bindings_suspend_except_43,
	gp_owner_suspend_except_43,
	gp_second_model_set,
	/* 40 */ gp_point_place,
	gp_sound_volume_adjust_set,
	gp_sound_note_adjust_set,
	gp_sound_volume_adjust_get,
	gp_sound_note_adjust_get,
	gp_sound_detach_all,
	gp_sound_set_key,
	gp_sound_voice_get,
	gp_class_part_sprite_get,
	gp_class_part_spurts_get,
	/* 50 */ gp_class_part_joint_get,
	gp_class_part_height_get,
	gp_vector_turn,
	gp_unfinished_native_53,
	gp_face_xz_direction,
	gp_velocity_to_point,
	gp_sound_detach,
	gp_sound_attach,
	gp_play_sound,
	gp_texture_attach,
	/* 60 */ gp_hud_meter2_tick,
	gp_steam_effect,
	gp_item_texture_attach,
	gp_gun_texture_set_attach,
	gp_spark_pair_draw,
	gp_shoot_from_joint,
	gp_shot_textures_attach,
	gp_thruster_flames_draw,
	gp_entity_with_model_find,
	gp_model_marker_get,
	/* 70 */ gp_model_marker_count_get,
	gp_solid_word_get,
	gp_own_level_variable_set,
	gp_own_level_variable_get,
	gp_own_level_variable_clear,
	gp_own_level_variable_declare,
	gp_model_marker_approach,
	gp_shared_object_take,
	gp_own_spawn_delay_set_2,
	gp_own_spawn_delay_set,
	/* 80 */ gp_class_socket_weapon_get,
	gp_parent_leave,
	gp_model_number,
	gp_baked_pose_free,
	gp_faces_fall_apart,
	gp_model_tint,
	gp_pose_bake,
	gp_light_colour_set,
	gp_caller_distance_squared,
	gp_call_all,
	/* 90 */ gp_unfinished_native_90,
	gp_is_solid,
	gp_seeking_shot_find,
	gp_class_socket_place_get,
	gp_particles_spawn,
	gp_shoot,
	gp_item_find,
	gp_item_apply,
	gp_shot_effects_tick,
	gp_weapon_hit,
	/* 100 */ gp_item_texture_attach,
	gp_gun_textures_attach,
	gp_shots_silence,
	gp_weapon_target_find,
	gp_event_broadcast,
	gp_entity_not_in_game_get,
	gp_entity_in_game_get,
	gp_on_joint_set,
	gp_damage,
	gp_jet_pack_set,
	/* 110 */ gp_joint_link,
	gp_face_set,
	gp_model_last_frame,
	gp_unfinished_native_113,
	gp_unfinished_native_114,
	gp_unfinished_native_115,
	gp_unfinished_native_116,
	gp_unfinished_native_117,
	gp_unfinished_native_118,
	gp_unfinished_native_119,
	/* 120 */ gp_camera_player_follow,
	gp_camera_watch,
	gp_laser_fire,
	gp_angle_difference,
	gp_length,
	gp_seek,
	gp_heading_from_point,
	gp_heading_of_way,
	gp_animate_loop,
	gp_animation_step_round,
	/* 130 */ gp_animate,
	gp_animation_start_again,
	gp_animation_blend_again,
	gp_animation_start,
	gp_animation_blend,
	gp_animation_step,
	gp_velocity_set_forward,
	gp_animation_pop,
	gp_animation_push,
	gp_speed_squared,
	/* 140 */ gp_unfinished_native_140,
	gp_waypoint_wait,
	gp_home_near_wait,
	gp_player_near_wait,
	gp_animation_blend_wait,
	gp_probe_reach_animate,
	gp_animation_set,
	gp_unfinished_native_147,
	gp_player_heading,
	gp_player_z,
	/* 150 */ gp_player_y,
	gp_player_x,
	gp_heading_from_player,
	gp_entity_flags_get,
	gp_entity_flags_set,
	gp_offset_turn,
	gp_vector_between,
	gp_velocity_set,
	gp_move_and_react,
	gp_move,
	/* 160 */ gp_entity_spawn_attached,
	gp_entity_spawn,
	gp_entity_free,
	gp_kill,
	gp_probe_mask_set,
	gp_gravity_set,
	gp_damping_set,
	gp_middle_set,
	gp_size_set,
	gp_safe_places_clear,
	/* 170 */ gp_safe_places_restart,
	gp_player_animations_choose,
	gp_animation_set_try,
	gp_unused_word_reset,
	gp_player_animations_load,
	gp_animation_slot_release,
	gp_animation_slot_take,
	gp_animation_slot_in_use_set,
	gp_animation_slot_in_use_get,
	gp_player_animations_load_2,
	/* 180 */ gp_self,
	gp_waypoint_flags,
	gp_script_byte_set,
	gp_script_byte_get,
	gp_camera_speeds_reset,
	gp_camera_speeds_set,
	gp_camera_mode_accept,
	gp_camera_mode_set,
	gp_tint_set,
	gp_behaviour_remove,
	/* 190 */ gp_behaviour_add,
	gp_behaviour_set,
	gp_think_off,
	gp_think_on,
	gp_babe_get,
	gp_babe_set,
	gp_model_is,
	gp_far_from_player_free,
	gp_waypoint_find_near_player,
	gp_script_byte_find,
	/* 200 */ gp_swap,
	gp_getanglexy,
	gp_heading_get,
	gp_waypoint_z,
	gp_waypoint_y,
	gp_waypoint_x,
	gp_script_byte_set,
	gp_script_byte_get,
	gp_entity_distance,
	gp_point_distance,
	/* 210 */ gp_waypoint_distance,
	gp_home_to_point_distance,
	gp_player_distance_get,
	gp_angle_approach,
	gp_approach,
	gp_class_animation_set,
	gp_unused_joint_set,
	gp_body_joint_set,
	gp_look_joint_set,
	gp_aim_joint_set,
	/* 220 */ gp_look_heading,
	gp_look_point,
	gp_look_player,
	gp_aim_heading,
	gp_aim_point,
	gp_aim_player,
	gp_joint_point_get,
	gp_track_from_waypoint,
	gp_track_home,
	gp_track_angles,
	/* 230 */ gp_track_point,
	gp_track_entity,
	gp_track_player,
	gp_script_bytes_copy,
	gp_track_pop,
	gp_track_push,
	gp_look_speed_set,
	gp_aim_speed_set,
	gp_track_speed_set,
	gp_player_heading_set,
	/* 240 */ gp_level_flag_clear,
	gp_level_flag_set,
	gp_unfinished_native_242,
	gp_unfinished_native_243,
	gp_unfinished_native_244,
	gp_unfinished_native_245,
	gp_touched_ground_get,
	gp_animation_sets_used,
	gp_view_place_take,
	gp_class_apply,
	/* 250 */ gp_unfinished_operator_250,
	gp_unfinished_operator_251,
	gp_unfinished_operator_252,
	gp_assign_push,
	gp_unfinished_operator_254,
	gp_unfinished_operator_255,
	gp_unfinished_operator_256,
	gp_unfinished_operator_257,
	gp_unfinished_operator_258,
	gp_unfinished_operator_259,
	/* 260 */ gp_unfinished_operator_260,
	gp_add_assign_push,
	gp_unfinished_operator_262,
	gp_unfinished_operator_263,
	gp_unfinished_operator_264,
	gp_unfinished_operator_265,
	gp_unfinished_operator_266,
	gp_unfinished_operator_267,
	gp_unfinished_operator_268,
	gp_unfinished_operator_269,
	/* 270 */ gp_unfinished_operator_270,
	gp_unfinished_operator_271,
	gp_unfinished_operator_272,
	gp_unfinished_operator_273,
	gp_shift_left_assign,
	gp_shift_right_assign,
	gp_assign,
	gp_bit_or_assign,
	gp_bit_xor_assign,
	gp_bit_and_assign,
	/* 280 */ gp_unfinished_operator_280,
	gp_multiply_assign,
	gp_divide_assign,
	gp_subtract_assign,
	gp_add_assign,
	gp_unfinished_operator_285,
	gp_unfinished_operator_286,
	gp_unfinished_operator_287,
	gp_unfinished_operator_288,
	gp_unfinished_operator_289,
	/* 290 */ gp_unfinished_operator_290,
	gp_unfinished_operator_291,
	gp_negate_push,
	gp_logical_not_push,
	gp_unfinished_operator_294,
	gp_unfinished_operator_295,
	gp_unfinished_operator_296,
	gp_unfinished_operator_297,
	gp_unfinished_operator_298,
	gp_unfinished_operator_299,
	/* 300 */ gp_logical_not,
	gp_bit_not,
	gp_sign,
	gp_absolute,
	gp_negate,
	gp_unfinished_operator_305,
	gp_unfinished_operator_306,
	gp_unfinished_operator_307,
	gp_unfinished_operator_308,
	gp_unfinished_operator_309,
	/* 310 */ gp_unfinished_operator_310,
	gp_unfinished_operator_311,
	gp_unfinished_operator_312,
	gp_unfinished_operator_313,
	gp_unfinished_operator_314,
	gp_unfinished_operator_315,
	gp_unfinished_operator_316,
	gp_unfinished_operator_317,
	gp_bit_or_saved_push,
	gp_bit_and_saved_push,
	/* 320 */ gp_divide_saved_push,
	gp_multiply_saved_push,
	gp_subtract_saved_push,
	gp_add_saved_push,
	gp_unfinished_operator_324,
	gp_unfinished_operator_325,
	gp_unfinished_operator_326,
	gp_unfinished_operator_327,
	gp_unfinished_operator_328,
	gp_unfinished_operator_329,
	/* 330 */ gp_unfinished_operator_330,
	gp_unfinished_operator_331,
	gp_unfinished_operator_332,
	gp_unfinished_operator_333,
	gp_unfinished_operator_334,
	gp_unfinished_operator_335,
	gp_unfinished_operator_336,
	gp_unfinished_operator_337,
	gp_unfinished_operator_338,
	gp_unfinished_operator_339,
	/* 340 */ gp_unfinished_operator_340,
	gp_unfinished_operator_341,
	gp_unfinished_operator_342,
	gp_unfinished_operator_343,
	gp_unfinished_operator_344,
	gp_unfinished_operator_345,
	gp_remainder_push,
	gp_unfinished_operator_347,
	gp_unfinished_operator_348,
	gp_bit_xor_push,
	/* 350 */ gp_bit_or_push,
	gp_bit_and_push,
	gp_divide_push,
	gp_multiply_push,
	gp_subtract_push,
	gp_add_push,
	gp_unfinished_operator_356,
	gp_unfinished_operator_357,
	gp_unfinished_operator_358,
	gp_unfinished_operator_359,
	/* 360 */ gp_shift_left_push,
	gp_shift_right_push,
	gp_unfinished_operator_362,
	gp_unfinished_operator_363,
	gp_unfinished_operator_364,
	gp_unfinished_operator_365,
	gp_load_push,
	gp_unfinished_operator_367,
	gp_unfinished_operator_368,
	gp_minimum_saved,
	/* 370 */ gp_maximum_saved,
	gp_unfinished_operator_371,
	gp_unfinished_operator_372,
	gp_less_saved,
	gp_greater_saved,
	gp_bit_xor_saved,
	gp_bit_or_saved,
	gp_bit_and_saved,
	gp_divide_saved,
	gp_multiply_saved,
	/* 380 */ gp_subtract_saved,
	gp_add_saved,
	gp_greater_or_equal_saved,
	gp_less_or_equal_saved,
	gp_unfinished_operator_384,
	gp_shift_right_saved,
	gp_not_equal_saved,
	gp_equal_saved,
	gp_logical_or_saved,
	gp_logical_and_saved,
	/* 390 */ gp_unfinished_operator_390,
	gp_unfinished_operator_391,
	gp_unfinished_operator_392,
	gp_minimum,
	gp_unfinished_operator_394,
	gp_unfinished_operator_395,
	gp_unfinished_operator_396,
	gp_remainder,
	gp_greater,
	gp_less,
	/* 400 */ gp_unfinished_operator_400,
	gp_bit_or,
	gp_bit_and,
	gp_divide,
	gp_multiply,
	gp_subtract,
	gp_add,
	gp_decrement,
	gp_increment,
	gp_less_or_equal,
	/* 410 */ gp_greater_or_equal,
	gp_shift_left,
	gp_shift_right,
	gp_not_equal,
	gp_equal,
	gp_logical_or,
	gp_logical_and,
	gp_load,
	gp_locals_reserve,
	gp_result_push,
	/* 420 */ gp_jump_unless_equal,
	gp_result_save,
	gp_model_translucent_set,
	error_report_only,
	gp_unfinished_native_424,
	gp_model_texture_users_get,
	gp_model_texture_clut_y_get,
	gp_model_texture_clut_x_get,
	gp_model_texture_bits_get,
	gp_model_texture_v_get,
	/* 430 */ gp_model_texture_u_get,
	gp_model_texture_width_get,
	gp_model_texture_height_get,
	gp_model_texture_width_get,
	gp_unfinished_native_434,
	gp_cues_end,
	gp_cue_add_mark,
	gp_cue_add_negative,
	gp_cue_add,
	gp_actor_cue_add,
	/* 440 */ gp_camera_cue_add,
	gp_cue_list_choose,
	gp_class_eyes_script_set,
	gp_class_script_set,
	gp_class_end,
	gp_class_shot_frames_set,
	gp_class_part_add,
	gp_class_animation_flags_set,
	gp_class_animation_rate_set,
	gp_class_gravity_set,
	/* 450 */ gp_class_damping_set,
	gp_class_size_set,
	gp_class_marker_add,
	gp_class_markers_set,
	gp_class_shot_damage_set,
	gp_class_socket_set,
	gp_class_active_range_set,
	gp_class_near_range_set,
	gp_class_sight_range_set,
	gp_class_sight_angle_set,
	/* 460 */ gp_class_clip_add,
	gp_class_contact_damage_set,
	gp_class_health_set,
	gp_class_begin,
	gp_classes_clear,
	gp_hud_mode,
	gp_once_flag_set,
	gp_cheats_test,
	gp_cheats_set,
	gp_print_text,
	/* 470 */ gp_bindings_resume,
	gp_bindings_suspend,
	gp_hub_return_open,
	gp_model_load_argument_set,
	gp_sine_less_2048,
	gp_pending_health_give,
	gp_reads_wait,
	gp_unfinished_native_477,
	gp_unfinished_native_478,
	gp_unfinished_native_479,
	/* 480 */ gp_script_find,
	gp_section_release,
	gp_section_request,
	gp_screen_quad,
	gp_sound_volume_at_distance,
	gp_square_root,
	gp_player_distance_squared,
	gp_blo_evict,
	gp_draw_distance_set,
	gp_background_colour_set,
	/* 490 */ gp_level_visible_set,
	gp_music_volume_restore,
	gp_music_dim,
	gp_voice_level_get,
	gp_voice_level_set,
	gp_pad_1_buttons,
	gp_unfinished_native_496,
	gp_vector_scale,
	gp_vector_length,
	gp_emitter_life_set,
	/* 500 */ gp_emitter_move,
	gp_player_state_reset,
	gp_unfinished_native_502,
	gp_ant_wizard_line_play_at,
	gp_swamp_boss_line_play_at,
	gp_line_control,
	gp_line_play_at,
	gp_player_line_play,
	gp_dialogue_once,
	gp_thread_on,
	/* 510 */ gp_dialogue,
	gp_global_variable_get,
	gp_global_variable_set,
	gp_bank_sound_volume_set,
	gp_voices_silence,
	gp_music_load,
	gp_music_load_and_play,
	gp_level_sound_banks_load,
	gp_sound_note_get,
	gp_sound_note_set,
	/* 520 */ gp_player_hurt,
	gp_unset_groups_free,
	gp_parent_wake,
	gp_unfinished_native_523,
	gp_unfinished_native_524,
	gp_unfinished_native_525,
	gp_unfinished_native_526,
	gp_unfinished_native_527,
	gp_unfinished_native_528,
	gp_item_pick,
	/* 530 */ gp_player_death_show,
	gp_babes_counts_get,
	gp_babes_counts_draw,
	gp_unfinished_native_533,
	gp_unfinished_native_534,
	gp_unfinished_native_535,
	gp_player_standing_get,
	gp_clear_colour_set,
	gp_save_request,
	gp_entity_by_model_start_get,
	/* 540 */ gp_yellow_screen_draw,
	gp_player_restore,
	gp_unfinished_native_542,
	gp_unfinished_native_543,
	gp_timing_pattern_set,
	gp_timing_pattern_get,
	gp_unfinished_native_546,
	gp_unfinished_native_547,
	gp_reward_give,
	gp_unfinished_native_549,
	/* 550 */ gp_pan_angle,
	gp_module_unload,
	gp_owner_resume,
	gp_owner_suspend,
	gp_model_find,
	gp_event_send,
	gp_entity_by_model_get,
	gp_charge_slot_allocate,
	gp_shot_place,
	gp_spark_burst_draw,
	/* 560 */ gp_light_ring_draw,
	gp_gun_drop,
	gp_sine,
	gp_unfinished_native_563,
	gp_unfinished_native_564,
	gp_unfinished_native_565,
	gp_unfinished_native_566,
	gp_game_get,
	gp_unfinished_native_568,
	gp_camera_shake_set,
	/* 570 */ gp_pad_vibration_set,
	gp_floor_height_2,
	gp_floor_height,
	gp_blf_wave_table_init,
	gp_sprite_square,
	gp_sprite_node_free,
	gp_vortex_sprite_new,
	gp_sprite_node_new,
	gp_blasto_emblem,
	gp_effect_spawn,
	/* 580 */ gp_sprite_effect_rescale,
	gp_sprite_record_position_set,
	gp_hud_meter_tick,
	gp_sprite_record_position_get,
	gp_sprite_records_hide,
	gp_sprite_record_hide,
	gp_sprite_record_end,
	gp_sprite_records_end,
	gp_sprite_colour_get,
	gp_sprite_record_scale_set,
	/* 590 */ gp_sprite_record_ending,
	gp_sprite_record_freeze,
	gp_sprite_effect_size,
	gp_sprite_colour_set,
	gp_emitter_colour_set,
	gp_emitter_range_set,
	gp_emitter_start,
	gp_other_threads_end,
	gp_bindings_free,
	gp_unbind,
	/* 600 */ gp_array_address,
	gp_array_set,
	gp_array_get,
	gp_array_free,
	gp_array_allocate,
	gp_drawn_part_clear,
	gp_drawn_part_set,
	gp_random,
	gp_thread_resume,
	gp_thread_suspend,
	/* 610 */ gp_threads_suspend_count,
	gp_model_load,
	gp_entity_script_byte_set,
	gp_entity_script_byte_get,
	gp_entity_attribute_get,
	gp_entity_attribute_set,
	gp_unfinished_native_616,
	gp_unfinished_native_617,
	gp_unfinished_native_618,
	gp_unfinished_native_619,
	/* 620 */ gp_unfinished_native_620,
	gp_unfinished_native_621,
	gp_unfinished_native_622,
	gp_unfinished_native_623,
	gp_unfinished_native_624,
	gp_bark_play,
	gp_cry_play_at,
	gp_sound_stop,
	gp_bank_sound_volume_get,
	gp_sound_play_panned,
	/* 630 */ gp_sound_play,
	gp_xa_play_second,
	gp_reverb_off,
	gp_reverb_on,
	gp_reverb_set,
	gp_music_level_load,
	gp_result_one,
	gp_seq_rule_count,
	gp_seq_rule_set,
	gp_seq_rule_get,
	/* 640 */ gp_seq_rule_set,
	gp_music_value_set,
	gp_mark_variable_set,
	gp_mark_variable_get,
	gp_sound_group_volume_get,
	gp_unfinished_native_645,
	gp_hurt_voice_play,
	gp_canned_play,
	gp_level_common_bank,
	gp_level_ambient_bank,
	/* 650 */ gp_level_enemy_bank,
	gp_xa_play,
	gp_music_stop,
	gp_music_resume,
	gp_music_level_load_and_play,
	gp_attached_sounds_unmark,
	gp_attached_sounds_fade_out,
	gp_sound_play_once,
	gp_sound_group_volumes_set,
	gp_call_take,
	/* 660 */ gp_call_wait,
	gp_entity_call,
	gp_owner_leave,
	gp_owner_enter,
	gp_wake_wait,
	gp_thread_wake,
	gp_was_woken,
	gp_thread_start,
	gp_thread_start,
	gp_sibling_thread_start,
	/* 670 */ gp_sibling_thread_start,
	gp_child_thread_start,
	gp_child_thread_start,
	gp_debug_print,
	gp_debug_print_2,
	gp_jump_if_zero,
	gp_unfinished_native_676,
	gp_thread_end,
	gp_unfinished_native_678,
	gp_call,
	/* 680 */ gp_pop_assign,
	gp_push,
	gp_parent_end,
	gp_return,
	gp_on,
	gp_unfinished_native_685,
	gp_thread_name_set,
	gp_sleep,
	gp_jump,
	gp_unfinished_native_689,
	/* 690 */ gp_unfinished_native_690,
	gp_background_set,
	gp_unfinished_native_692,
	gp_unfinished_native_693,
	gp_own_attribute_get,
	gp_own_attribute_set,
	gp_unfinished_native_696,
	gp_unfinished_native_697,
	gp_unfinished_native_698,
	gp_level_flag_entities_end,
	/* 700 */ gp_unfinished_native_700,
	gp_unfinished_native_701,
	gp_safe_places_restart_2,
	gp_last_level_set,
	gp_player_held_animation_start,
	0
};

static char variant_name[32];	/* name_with_number's */
int pop_number;	/* how many values the running instruction takes off the stack at its end */
int next_gp_operands;	/* the position behind what has been read of it */
FoundExport ScriptExportFound;	/* what gp_export_lookup and its relatives found last */
BindingLink *first_binding;	/* all bindings */

HandlePool *thread_pool = 0;	/* of the GpThreads (main.c makes it) */
HandlePool *binding_pool = 0;	/* of the EventBindings (main.c makes it) */
HandlePool *call_frame_pool = 0;	/* of the CallFrames (main.c makes it) */
HandlePool *stack_segment_pool = 0;	/* of the StackSegments (main.c makes it) */
ScriptModule *script_module_list = 0;	/* the loaded script files */
ScriptArray *script_array_list = 0;	/* the arrays the scripts share by number */
int script_array_next_number = 0;
GpThread *thread_list = 0;	/* all threads */
EventBinding *global_bindings = 0;	/* those of the events that reach every owner */

/* A section's exports and code are here: keep copies of them. */
void gp_section_load(ScriptSection *section, void *exports, void *code)
{
	section->exports = heap_allocate_array(sizeof(ScriptExport), section->export_count + 1);
	memory_copy(section->exports, exports, section->export_count * sizeof(ScriptExport));
	section->code = heap_allocate_clear(section->code_size, 0, 1);
	memory_copy(section->code, code, section->code_size);
	section->loaded = 1;
	section->loading = 0;
}

/* The scripts' checks for mistakes nothing can mend: empty in the game as it was sold.  It has no result, which the checks of
   variables give on as an address. */
int gp_fatal(char *message) {}

/* Frees what a section has in memory: it is loaded again when it is needed. */
void gp_section_data_free(ScriptSection *section)
{
	heap_free_if_set(section->exports);
	section->exports = 0;
	heap_free_if_set(section->code);
	section->code = 0;
	section->loaded = 0;
	section->loading = 0;
}

/* One user more of a section and its script file. */
void gp_export_retain(ScriptSection *section)
{
	section->users++;
	section->module->users++;
}

/* One user less; a section nothing uses loses its data when it is to go. */
void gp_export_release(ScriptSection *section)
{
	section->users--;
	section->module->users--;
	if (section->users == 0 && section->goes)
		gp_section_data_free(section);
}

/* The section of this name in the script file of this name, or 0. */
ScriptSection *gp_section_find(char *module_name, char *name)
{
	ScriptModule *module = gp_module_find(module_name);
	ScriptSection *section;

	if (module == 0)
		return 0;
	for (section = module->sections; section != 0; section = section->next)
		if (strcmp(section->name, name) == 0)
			return section;
	return 0;
}

/* Frame callback: takes over a section that has been read. */
void gp_section_parse(u_char *buffer, ScriptSection *section)
{
	gp_section_load(section, buffer + section->buffer_start, buffer + section->buffer_start + section->exports_size);
	heap_free_if_set(buffer);
	file_close(&section->module->file);
}

/* A section has been read: it is taken over in the next frame. */
void gp_section_read_done(u_char *buffer, ScriptSection *section)
{
	section->buffer_start = cd_queue_head->start_offset;
	frame_callback_add(gp_section_parse, (int)buffer, section);
}

/* Start to read a section of a script file unless it is loaded or being read; 0: there is no such section. */
ScriptSection *gp_module_load(char *module_name, char *name)
{
	char path[256];
	ScriptSection *section;

	section = gp_section_find(module_name, name);
	if (section == 0)
		return 0;
	if (section->loaded || section->loading)
		return section;
	sprintf(path, "MODULES\\%s.gp", section->module->name);
	if (section->module->file == 0)
		section->module->file = cd_file_open(path, 0, 0, 1);
	section->loading = 1;
	file_read_span_in_background(section->module->file, section->file_offset, section->file_size, gp_section_read_done, 0,
	                             (int)section, 0, 0, (int)blf_highest_priority, "pathkern.c", 311, 0, 1);
	return section;
}

/* Takes a section out of its script file and frees it. */
void gp_section_unload(ScriptModule *module, ScriptSection *section)
{
	gp_section_data_free(section);
	if (section->next != 0)
		section->next->previous = section->previous;
	if (section->previous != 0)
		section->previous->next = section->next;
	else
		module->sections = section->next;
	heap_free_if_set(section);
}

/* The loaded script file with this name, or 0. */
ScriptModule *gp_module_find(char *name)
{
	ScriptModule *module;

	for (module = script_module_list; module != 0; module = module->next)
		if (strcmp(module->name, name) == 0)
			return module;
	return 0;
}

/* Takes over a script file that has been read: makes its record and one for each of its sections, and loads the section COMMON. */
ScriptModule *gp_module_register(char *data, char *name)
{
	ScriptFile *file = (ScriptFile *)data;
	ScriptFileSection *sections = file->sections;
	ScriptModule *module;
	ScriptSection *section;
	char text[80];	/* nothing uses it */
	int index;

	module = heap_allocate_array(sizeof(ScriptModule), 1);
	for (index = 0; index < file->section_count; index++) {
		section = heap_allocate_array(sizeof(ScriptSection), 1);
		if ((section->next = module->sections) != 0)
			section->next->previous = section;
		module->sections = section;
		section->module = module;
		section->file_offset = sections[index].file_offset;
		section->file_size = sections[index].file_size;
		section->exports_size = sections[index].exports_size;
		section->code_size = sections[index].code_size;
		section->export_count = sections[index].export_count;
		strncpy(section->name, sections[index].name, 8);
		if (strcmp(section->name, "COMMON") == 0)
			module->common = section;
	}
	if (module->common == 0)
		error_report("No COMMON section!\n");
	strcpy(module->name, name);
	if ((module->next = script_module_list) != 0)
		module->next->previous = module;
	script_module_list = module;
	gp_section_load(module->common, data + module->common->file_offset, data + module->common->file_offset + module->common->exports_size);
	return module;
}

/* Free a script file with its sections when nothing runs its code. */
void gp_module_release(ScriptModule *module)
{
	if (module->users == 0) {
		while (module->sections != 0)
			gp_section_unload(module, module->sections);
		if (module->next != 0)
			module->next->previous = module->previous;
		if (module->previous != 0)
			module->previous->next = module->next;
		else
			script_module_list = module->next;
		heap_free_if_set(module);
	}
}

/* Takes over a script file that has been read (gp_module_register). */
void gp_module_add(void *data, char *name)
{
	gp_module_register(data, name);
}

/* Call an owner's scripts: keep the arguments for them and post EVENT_CALLED. */
CallFrame *call_frame_push(ScriptOwner *called, ScriptOwner *caller, int event, int *arguments, int count)
{
	CallFrame *frame;
	int number;

	frame = handle_pool_allocate(call_frame_pool);
	if (called->call_frames != 0)
		called->call_frames->previous = frame;
	frame->next = called->call_frames;
	frame->previous = 0;
	frame->caller = caller;
	called->call_frames = frame;
	frame->event = event;
	for (number = 0; number < count; number++)
		frame->arguments[number] = arguments[number];
	gp_event_post(called, EVENT_CALLED, 0);
	return frame;
}

/* The oldest call of an owner that has not been read, or 0. */
CallFrame *call_frame_oldest(ScriptOwner *owner)
{
	CallFrame *frame = owner->call_frames;

	if (frame == 0)
		return 0;
	while (frame->next != 0)
		frame = frame->next;
	return frame;
}

/* Takes the arguments of a call off a record and frees them. */
void call_frame_free(ScriptOwner *owner, CallFrame *frame)
{
	if (frame->next != 0)
		frame->next->previous = frame->previous;
	if (frame->previous != 0)
		frame->previous->next = frame->next;
	else
		owner->call_frames = frame->next;
	handle_pool_free(call_frame_pool, frame);
}

/* Put a script variable into the first free record.  Levels 8 and 9 share the variables of level 7, and levels 14, 21, 23
   and 24 those of level 17. */
void saved_variable_register(VariableName *name, int level, int index, int value)
{
	SavedVariable *record;
	int slot;

	if (level == 8 || level == 9)
		level = 7;
	if (level == 23 || level == 24 || level == 21 || level == 14)
		level = 17;
	for (slot = 0; slot < SAVED_VARIABLES; slot++) {
		if (saved_variable_records[slot].name.letters[0] == 0)
			break;
	}
	record = &saved_variable_records[slot];
	record->name = *name;
	record->index = index;
	record->value = value;
	record->level = level;
}

/* An unfinished stub: empty, nothing calls it. */
void saved_variable_unfinished(void)
{
}

/* Makes a saved record free; 0: none is given. */
void saved_variable_clear(SavedVariable *record)
{
	if (record != 0)
		record->name.letters[0] = 0;
}

/* The saved record of a script variable, or 0 when it has none (saved_variable_register has the shared levels). */
SavedVariable *saved_variable_find(VariableName *name, int level, int index)
{
	int slot;

	if (level == 8 || level == 9)
		level = 7;
	if (level == 23 || level == 24 || level == 21 || level == 14)
		level = 17;
	for (slot = 0; slot < SAVED_VARIABLES; slot++) {
		if (saved_variable_records[slot].name.letters[0] == name->letters[0] &&
			saved_variable_records[slot].name.letters[1] == name->letters[1] &&
			saved_variable_records[slot].index == index && saved_variable_records[slot].level == level)
			return &saved_variable_records[slot];
	}
	return 0;
}

/* Puts a value on a stack; `address`: where the variable it came from is, 0 for a value of its own. */
void gp_stack_push(StackSegment **stack, int value, void *address)
{
	StackSegment *segment;

	if (*stack != 0 && (*stack)->count != 8) {
		(*stack)->addresses[(*stack)->count] = address;
		(*stack)->values[(*stack)->count++] = value;
	} else {
		segment = handle_pool_allocate(stack_segment_pool);
		segment->values[0] = value;
		segment->addresses[0] = address;
		segment->count = 1;
		if (*stack != 0)
			(*stack)->previous = segment;
		segment->previous = 0;
		segment->next = *stack;
		*stack = segment;
	}
}

/* Takes the last value off a stack; 0 when it is empty. */
int gp_stack_pop(StackSegment **stack)
{
	StackSegment *segment = *stack;
	int value;

	if (segment == 0)
		return 0;
	value = segment->values[--segment->count];
	if (segment->count == 0) {
		if (segment->next != 0)
			segment->next->previous = 0;
		*stack = segment->next;
		handle_pool_free(stack_segment_pool, segment);
	}
	return value;
}

/* The value `depth` places down a stack (-1: the last one); 0 when it is empty. */
int gp_stack_value(StackSegment **stack, int depth)
{
	StackSegment *segment = *stack;

	depth = ~depth;
	if (segment == 0)
		return 0;
	for (; segment != 0; segment = segment->next) {
		if (depth < segment->count)
			break;
		depth -= segment->count;
	}
	return segment->values[segment->count - depth - 1];
}

/* Where the value `depth` places down a stack (-1: the last one) is kept: the variable it came from, or its place on
   the stack; 0 when the stack is empty. */
void *gp_stack_address(StackSegment **stack, int depth)
{
	StackSegment *segment = *stack;
	void *address;

	depth = ~depth;
	if (segment == 0)
		return 0;
	for (; segment != 0; segment = segment->next) {
		if (depth < segment->count)
			break;
		depth -= segment->count;
	}
	address = segment->addresses[segment->count - depth - 1];
	if (address == 0)
		address = &segment->values[segment->count - depth - 1];
	return address;
}

/* Ends a script thread: takes it out of the lists, ends its children and the bindings that end with it, and frees its stacks and
   its record.  When it is the running one, the next takes its place. */
void gp_thread_free(GpThread *thread)
{
	EventBinding *binding, *next;

	if (thread == gp_thread)
		gp_thread = gp_thread->next;
	if (thread->next != 0)
		thread->next->previous = thread->previous;
	if (thread->previous != 0)
		thread->previous->next = thread->next;
	else
		thread_list = thread->next;
	if (thread->parent == 0) {
		if (thread->older != 0)
			thread->older->newer = thread->newer;
		if (thread->newer != 0)
			thread->newer->older = thread->older;
		else
			thread->owner->threads = thread->older;
	} else {
		if (thread->older != 0)
			thread->older->newer = thread->newer;
		if (thread->newer != 0)
			thread->newer->older = thread->older;
		else
			thread->parent->children = thread->older;
	}
	while (thread->children != 0)
		gp_thread_free(thread->children);
	for (binding = thread->bindings; binding != 0; binding = next) {
		next = binding->next_of_thread;
		gp_binding_free(binding);
	}
	while (thread->return_stack != 0)
		gp_stack_pop(&thread->return_stack);
	while (thread->stack != 0)
		gp_stack_pop(&thread->stack);
	gp_export_release(thread->section);
	handle_pool_free(thread_pool, thread);
}

/* Start a thread at a position of a section, counted from its export's start (one in the common section: as it is), as a
   child of a thread or as its owner's. */
GpThread *gp_thread_allocate(ScriptOwner *owner, ScriptSection *section, int index, int position, GpThread *parent)
{
	GpThread *thread, *last;

	thread = handle_pool_allocate(thread_pool);
	if (thread_list == 0) {
		thread->next = 0;
		thread_list = thread;
	} else {
		for (last = thread_list; last->next != 0; last = last->next)
			;
		thread->next = last->next;
		if (thread->next != 0)
			thread->next->previous = thread;
		last->next = thread;
		thread->previous = last;
	}
	if (parent == 0) {
		if (owner->threads != 0)
			owner->threads->newer = thread;
		thread->older = owner->threads;
		owner->threads = thread;
	} else {
		if (parent->children != 0)
			parent->children->newer = thread;
		thread->older = parent->children;
		parent->children = thread;
	}
	thread->parent = parent;
	thread->section = section;
	thread->export_index = index;
	if (position < COMMON_POSITION)
		thread->position = section->exports[index].position + position;
	else
		thread->position = position;
	thread->owner = owner;
	gp_export_retain(thread->section);
	return thread;
}

/* Starts a thread that runs the script of this name, and of this kind unless it is 0, for a record; or returns 0. */
GpThread *gp_spawn_named(void *owner, char *script, char *kind, GpThread *parent)
{
	FoundExport *found;

	if (kind != 0)
		found = gp_export_find_typed(script, kind);
	else
		found = gp_export_lookup(script);
	if (found == 0)
		return 0;
	return gp_thread_allocate(owner, found->section, found->index, 0, parent);
}

/* Gives a new thread its arguments. */
void gp_arguments_push(GpThread *thread, int count, va_list values)
{
	int number;

	if (thread != 0)
		for (number = 0; number < count; number++)
			gp_stack_push(&thread->stack, va_arg(values, int), 0);
}

/* Gives a new thread `count` arguments. */
void gp_thread_arguments_push(GpThread *thread, int count, ...)
{
	va_list arguments;

	va_start(arguments, count);
	gp_arguments_push(thread, count, arguments);
}

/* Runs every thread until it yields; frees those that have ended. */
void gp_threads_run(void)
{
	GpThread *thread;
	int bar = profiler_begin(255, 255, 255);

	gp_thread = thread_list;
	while (gp_thread != 0) {
		if (!gp_thread->ended)
			gp_thread_run(gp_thread);
		thread = gp_thread;
		gp_thread = gp_thread->next;
		if (thread->ended)
			gp_thread_free(thread);
	}
	profiler_end(bar);
}

/* The thread of this name in a list of threads and all they started, or 0.  The name is compared as two words. */
GpThread *gp_thread_find(GpThread *thread, char *name)
{
	GpThread *found;

	while (thread != 0) {
		if (((int *)name)[0] == ((int *)thread->name)[0] && ((int *)name)[1] == ((int *)thread->name)[1])
			return thread;
		if (thread->children != 0) {
			found = gp_thread_find(thread->children, name);
			if (found != 0)
				return found;
		}
		thread = thread->older;
	}
	return 0;
}

/* The script of this name in the loaded sections, or 0. */
FoundExport *gp_export_lookup(char *name)
{
	ScriptModule *module;
	ScriptSection *section;
	int index;

	for (module = script_module_list; module != 0; module = module->next) {
		for (section = module->sections; section != 0; section = section->next) {
			if (section->exports != 0) {
				for (index = 0; *(int *)section->exports[index].name != 0; index++) {
					if (strcmp(section->exports[index].name, name) == 0) {
						ScriptExportFound.section = section;
						ScriptExportFound.index = index;
						return &ScriptExportFound;
					}
				}
			}
		}
	}
	return 0;
}

/* The script of this name and kind (0: any kind) in the loaded sections, or 0. */
FoundExport *gp_export_find_typed(char *name, char *kind)
{
	ScriptModule *module;
	ScriptSection *section;
	int index;

	for (module = script_module_list; module != 0; module = module->next) {
		for (section = module->sections; section != 0; section = section->next) {
			if (section->exports != 0) {
				for (index = 0; *(int *)section->exports[index].name != 0; index++) {
					if (strcmp(section->exports[index].name, name) == 0
					    && (kind == 0 || strcmp(kind, section->exports[index].kind) == 0)) {
						ScriptExportFound.section = section;
						ScriptExportFound.index = index;
						return &ScriptExportFound;
					}
				}
			}
		}
	}
	return 0;
}

/* The same, but only the first four letters of the name count.  Nothing calls it. */
FoundExport *gp_export_find_by_letters(char *name, char *kind)
{
	ScriptModule *module;
	ScriptSection *section;
	int index;

	for (module = script_module_list; module != 0; module = module->next) {
		for (section = module->sections; section != 0; section = section->next) {
			if (section->exports != 0) {
				for (index = 0; *(int *)section->exports[index].name != 0; index++) {
					if (*(int *)section->exports[index].name == *(int *)name
					    && (kind == 0 || strcmp(kind, section->exports[index].kind) == 0)) {
						ScriptExportFound.section = section;
						ScriptExportFound.index = index;
						return &ScriptExportFound;
					}
				}
			}
		}
	}
	return 0;
}

/* Take a binding out of all its lists and free it. */
void gp_binding_free(EventBinding *binding)
{
	if (binding == 0)
		return;
	if (binding->event > 65535) {
		if (binding->next_global != 0)
			binding->next_global->previous_global = binding->previous_global;
		if (binding->previous_global != 0)
			binding->previous_global->next_global = binding->next_global;
		else
			global_bindings = binding->next_global;
	}
	if (binding->next != 0)
		binding->next->previous = binding->previous;
	if (binding->previous != 0)
		binding->previous->next = binding->next;
	else
		binding->owner->bindings = binding->next;
	if (binding->thread != 0) {
		if (binding->next_of_thread != 0)
			binding->next_of_thread->previous_of_thread = binding->previous_of_thread;
		if (binding->previous_of_thread != 0)
			binding->previous_of_thread->next_of_thread = binding->next_of_thread;
		else
			binding->thread->bindings = binding->next_of_thread;
	}
	gp_export_release(binding->section);
	if (binding->all.next != 0)
		binding->all.next->previous = binding->all.previous;
	if (binding->all.previous != 0)
		binding->all.previous->next = binding->all.next;
	else
		first_binding = binding->all.next;
	handle_pool_free(binding_pool, binding);
}

/* Start the thread of a binding with the event's arguments; a binding that does not stay goes. */
GpThread *gp_binding_start(ScriptOwner *owner, EventBinding *binding, int count, va_list values)
{
	GpThread *thread;

	if (binding != 0) {
		if (binding->started && binding->suspended)
			return 0;
		thread = gp_thread_allocate(binding->owner, binding->section, binding->export_index, binding->position, 0);
		if (count != 0)
			gp_arguments_push(thread, count, values);
		if ((thread->suspended = binding->suspended) != 0)
			binding->started = 1;
		if (!binding->stays)
			gp_binding_free(binding);
		return thread;
	}
	return 0;
}

/* An event reaches an owner at once, with arguments: start the threads bound to it. */
void gp_event_dispatch(ScriptOwner *owner, int event, int count, ...)
{
	va_list values;
	EventBinding *binding, *next;

	va_start(values, count);
	if (event > 65535)
		binding = global_bindings;
	else
		binding = owner->bindings;
	for (; binding != 0; binding = next) {
		next = event > 65535 ? binding->next_global : binding->next;
		if (binding->event == event && !binding->suspended)
			gp_binding_start(owner, binding, count, values);
	}
}

/* The same with the arguments in an array. */
void gp_event_send_arguments(ScriptOwner *owner, int event, int count, int *values)
{
	EventBinding *binding, *next;
	GpThread *thread;
	int number;

	if (event > 65535)
		binding = global_bindings;
	else
		binding = owner->bindings;
	for (; binding != 0; binding = next) {
		next = event > 65535 ? binding->next_global : binding->next;
		if (binding->event == event && !binding->suspended) {
			thread = gp_binding_start(owner, binding, 0, 0);
			if (thread != 0)
				for (number = 0; number < count; number++)
					gp_stack_push(&thread->stack, values[number], 0);
		}
	}
}

/* Sends an event with one argument, or without one when it is 0. */
void gp_event_post(void *owner, int event, int argument)
{
	if (argument != 0)
		gp_event_dispatch(owner, event, 1, argument);
	else
		gp_event_dispatch(owner, event, 0);
}

/* Bind code to an event of an owner, for as long as a thread lives when one is given. */
EventBinding *gp_binding_allocate(ScriptOwner *owner, ScriptSection *section, int index, int position, GpThread *thread, int event)
{
	EventBinding *binding;

	binding = handle_pool_allocate(binding_pool);
	if (owner->bindings != 0)
		owner->bindings->previous = binding;
	binding->next = owner->bindings;
	owner->bindings = binding;
	binding->event = event;
	binding->section = section;
	binding->export_index = index;
	binding->position = position;
	binding->all.next = first_binding;
	if (first_binding != 0)
		first_binding->previous = &binding->all;
	first_binding = &binding->all;
	gp_export_retain(section);
	binding->owner = owner;
	if (event > 65535) {
		if (global_bindings != 0)
			global_bindings->previous_global = binding;
		binding->next_global = global_bindings;
		global_bindings = binding;
	}
	binding->thread = thread;
	if (thread != 0) {
		if (thread->bindings != 0)
			thread->bindings->previous_of_thread = binding;
		binding->next_of_thread = thread->bindings;
		thread->bindings = binding;
	}
	return binding;
}

/* Ends all scripts of a record: its threads, what it does on events, and the arguments of calls. */
void gp_owner_end(ScriptOwner *owner)
{
	while (owner->threads != 0)
		gp_thread_free(owner->threads);
	while (owner->bindings != 0)
		gp_binding_free(owner->bindings);
	while (owner->call_frames != 0)
		call_frame_free(owner, owner->call_frames);
}

/* The name of a variant: the other name with the first number in this one, and what follows it, added. */
char *name_with_number(char *numbered, char *name)
{
	while (*numbered != 0) {
		if (*numbered >= '0' && *numbered <= '9') {
			sprintf(variant_name, "%s%s", name, numbered);
			return variant_name;
		}
		numbered++;
	}
	strcpy(variant_name, name);
	return variant_name;
}

/* An unfinished stub: empty, nothing calls it. */
void script_debug_unfinished(void) {}

/* An unfinished stub: it is called where a script made a mistake, just before that is reported. */
void script_error_unfinished(void) {}

/* An unfinished stub too: it only calls script_error_unfinished, and nothing calls it. */
void script_error_report_unfinished(void)
{
	script_error_unfinished();
}

/* The word of the running script at a position; one in the common section is of the script file's. */
#define script_word(at) \
    ((at) >= COMMON_POSITION ? thread->section->module->common->code[(at) - COMMON_POSITION] : thread->section->code[at])
/* A variable the script names: of the driven record, by its place there, or of the record a pointer there leads to, when the upper
   half is not 0: the pointer's place is in the lower half, the variable's in the upper one. */
#define variable_owner(operand) (*(u_char **)(gp_self_pointer + ((operand) & 0xFFFF)))
#define variable_address(operand) \
    ((operand) & 0xFFFF0000 ? variable_owner(operand) + (((unsigned int)(operand) >> 16) + 16) : gp_self_pointer + (operand))
#define variable_address_checked(operand) \
    ((operand) & 0xFFFF0000 ? (variable_owner(operand) != 0 \
	? (MainGameData->pointers_unchecked != 0 || record_is_alive(variable_owner(operand)) \
	    ? variable_owner(operand) + (((unsigned int)(operand) >> 16) + 16) : (u_char *)gp_fatal("indirect reference via invalid ptr!")) \
	: (u_char *)gp_fatal("indirect reference via NULL ptr!")) : gp_self_pointer + (operand))

/* Runs a script until it waits or ends. An instruction is one word: the number of its native (13 bits), then either
     - bit 13 set: the kind of its one argument (2 bits), which is the word's upper half; or
     - how many arguments it has (from bit 22), how many values it takes off the stack at the end (from bit 27), and the kinds of
       the first two arguments; the kinds of the others, eight to a word, and the arguments themselves stand behind it.
   The arguments are put in the scratchpad for the native, each with its kind (ARGUMENT_NUMBER ...).  What the native answers tells
   where to go on (GP_NEXT ...). */
void gp_thread_run(GpThread *thread)
{
	int stop = 0;
	int (**native)();
	int number, code, operand, immediate, place, words, result;
	unsigned int kinds;

	if (thread->suspended != 0)
		return;
	if (thread->asleep && --thread->sleep_time > 0)
		return;
	if (thread->other_owner != 0)
		gp_self_pointer = (u_char *)thread->other_owner + 16;
	else
		gp_self_pointer = (u_char *)thread->owner + 16;
	do {
		code = script_word(thread->position);
		native = &script_natives[code & 0x1FFF];
		if (code & 0x2000) {
			kinds = (code >> 14 & 3) + 1;
			pop_number = 0;
			scriptArgumentTotal = 1;
			immediate = 1;
		} else {
			kinds = code >> 14 & 0xFF;
			immediate = 0;
			pop_number = (unsigned int)code >> 27;
			scriptArgumentTotal = code >> 22 & 0x1F;
		}
		gp_thread = thread;
		script_instructions_run++;
		if (scriptArgumentTotal < 3)
			next_gp_operands = thread->position + 1;
		else {
			words = ((scriptArgumentTotal - 2) >> 3) + 2;	/* the instruction, and one more for each eight kinds */
			next_gp_operands = thread->position + words;
		}
		for (number = 0; number < scriptArgumentTotal; number++) {
			if (((number - 2) & 7) == 0)
				kinds = script_word(thread->position + ((number - 2) >> 3) + 1);
			if (!immediate)
				operand = script_word(next_gp_operands);
			else {
				if ((kinds & 0xF) == ARGUMENT_PLACE)
					operand = code & 0xFFFF0000;
				else
					operand = code >> 16;
				next_gp_operands--;
			}
			gp_argument_kind(number) = kinds & 0xF;
			place = next_gp_operands;
			switch (kinds & 0xF) {
			case ARGUMENT_SHORT:
				gp_argument(number) = operand < 0 ? (short)gp_stack_value(&gp_thread->stack, operand) : *(short *)variable_address_checked(operand);
				gp_argument_address(number) = (void *)variable_address(operand);
				break;
			case ARGUMENT_INT:
				gp_argument(number) = operand < 0 ? gp_stack_value(&gp_thread->stack, operand) : *(int *)variable_address_checked(operand);
				if (operand >= 0)
					gp_argument_address(number) = (void *)variable_address(operand);
				else
					gp_argument_address(number) = gp_stack_address(&gp_thread->stack, operand);
				break;
			case ARGUMENT_NAME:
				gp_argument_words(number)[0] = operand;
				next_gp_operands++;
				gp_argument_words(number)[1] = script_word(next_gp_operands);
				break;
			case ARGUMENT_TEXT:
				gp_argument_words(number)[0] = operand;
				next_gp_operands++;
				gp_argument_words(number)[1] = script_word(next_gp_operands);
				next_gp_operands++;
				gp_argument_words(number)[2] = script_word(next_gp_operands);
				next_gp_operands++;
				gp_argument_words(number)[3] = script_word(next_gp_operands);
				break;
			case ARGUMENT_PLACE:
				gp_argument(number) = (operand >> 16) + place;
				gp_argument_address(number) = 0;
				break;
			case ARGUMENT_COMMON_PLACE:
				gp_argument(number) = operand + COMMON_POSITION;
				gp_argument_address(number) = 0;
				break;
			case ARGUMENT_NUMBER:
				gp_argument(number) = operand;
				gp_argument_address(number) = 0;
				break;
			case ARGUMENT_NUMBER_2:
				gp_argument(number) = operand;
				gp_argument_address(number) = 0;
				break;
			}
			kinds >>= 4;
			next_gp_operands++;
		}
		result = (*native)();
		switch (result) {
		case GP_AGAIN:
			stop = 1;
			break;
		case GP_WAIT:
			stop = 1;
		case GP_NEXT:
			thread->position = next_gp_operands;
			while (pop_number > 0) {
				gp_stack_pop(&gp_thread->stack);
				pop_number--;
			}
			break;
		default:
			if (result <= 0) {
				thread->position = -result;
				while (pop_number > 0) {
					gp_stack_pop(&gp_thread->stack);
					pop_number--;
				}
			}
			break;
		}
	} while (!stop);
	if (thread->other_owner != 0 && thread->other_owner != thread->owner && thread->other_owner != (ScriptOwner *)MainGameData->player
	    && thread->other_owner != (ScriptOwner *)MainGameData)
		gp_fatal("Non-temporary Command Indirection!!  Use NewThread");
}

/* Script natives that were never written; no script calls them. */
int gp_unfinished_native_690(void) { return GP_NEXT; }
int gp_unfinished_native_689(void) {}

/* Script native: goes on at another position (argument 0), or in another script when it is a name; the thread ends when there is no
   such script. */
int gp_jump(void)
{
	FoundExport *found;

	if (gp_argument_kind(0) != ARGUMENT_NAME)
		return -gp_argument(0);
	found = gp_export_lookup(gp_argument_text(0));
	if (found == 0) {
		gp_thread->ended = 1;
		return GP_AGAIN;
	}
	gp_export_retain(found->section);
	gp_export_release(gp_thread->section);
	gp_thread->section = found->section;
	gp_thread->export_index = found->index;
	return -gp_thread->section->exports[gp_thread->export_index].position;
}

/* Script native: goes on at instruction argument 0 if result is 0 (a negative answer is a jump). */
int gp_jump_if_zero(void)
{
	if (gp_thread->result == 0)
		return -gp_arg0;
	return GP_NEXT;
}

/* Script native: the thread sleeps for argument 0 frames (at most 32767; 0: not at all), then goes on. */
int gp_sleep(void)
{
	int frames;

	if (gp_argument(0) > 32767)
		frames = 32767;
	else
		frames = gp_argument(0);
	if (gp_thread->asleep) {
		gp_thread->asleep = 0;
		return GP_NEXT;
	}
	if ((gp_thread->sleep_time = frames) == 0)
		return GP_NEXT;
	gp_thread->asleep = 1;
	return GP_AGAIN;
}

/* Script native: names the running thread. */
int gp_thread_name_set(void)
{
	*(ShortName *)gp_thread->name = *(ShortName *)gp_arguments[0].tail.text;
	return GP_NEXT;
}

/* Script native 685: never written; no script calls it. */
int gp_unfinished_native_685(void) { return GP_NEXT; }

/* Bind a script (a name) or a position of the running one (argument 0) to an event (argument 1) of whatever the script drives
   (driven_owner); argument 2: it stays after the event. */
void gp_bind(GpThread *thread)
{
	FoundExport *found;
	EventBinding *binding;

	if (gp_argument_kind(0) == ARGUMENT_NAME) {
		found = gp_export_lookup(gp_argument_text(0));
		if (found == 0)
			return;
		binding = gp_binding_allocate(driven_owner, found->section, found->index, 0, thread, gp_argument(1));
	} else {
		binding = gp_binding_allocate(driven_owner, gp_thread->section, gp_thread->export_index, gp_script_position(0), thread,
		                        gp_argument(1));
	}
	if (scriptArgumentTotal == 3)
		binding->stays = gp_argument(2);
}

/* Script native: from now on the owner runs a script (argument 0: its name or its position) on event argument 1; argument 2: also
   after the first time. */
int gp_on(void)
{
	gp_bind(0);
	return GP_NEXT;
}

/* Script native: the same, but only as long as the running thread lives. */
int gp_thread_on(void)
{
	gp_bind(gp_thread);
	return GP_NEXT;
}

/* Script native: returns to the caller, with argument 0 as the result; without a caller the thread ends. */
int gp_return(void)
{
	if (gp_thread->return_stack == 0) {
		gp_thread->ended = 1;
		pop_number = 0;
		return GP_AGAIN;
	}
	if (scriptArgumentTotal != 0)
		gp_thread->result = gp_arg0;
	pop_number += gp_stack_pop(&gp_thread->return_stack);
	return -gp_stack_pop(&gp_thread->return_stack);
}

/* Script native: ends the thread that started this one. */
int gp_parent_end(void)
{
	if (gp_thread->parent != 0)
		gp_thread->parent->ended = 1;
	return GP_NEXT;
}

/* Script native: puts argument 0 away for gp_pop_assign. */
int gp_push(void)
{
	gp_stack_push(&gp_thread->return_stack, gp_arg0, 0);
	return GP_NEXT;
}

/* Script native: the variable argument 0 takes what was put away last. */
int gp_pop_assign(void)
{
	if (gp_arguments[0].kind == ARGUMENT_SHORT)
		*(short *)gp_arguments[0].address = gp_stack_pop(&gp_thread->return_stack);
	else
		*(int *)gp_arguments[0].address = gp_stack_pop(&gp_thread->return_stack);
	return GP_NEXT;
}

/* Script native: calls the part of the script at position argument 0; gp_return comes back behind the call. */
int gp_call(void)
{
	gp_stack_push(&gp_thread->return_stack, next_gp_operands, 0);
	gp_stack_push(&gp_thread->return_stack, pop_number, 0);
	pop_number = 0;
	return -gp_arg0;
}

/* Script native 678: never written; no script calls it. */
int gp_unfinished_native_678(void) {}

/* Script native: ends the owner's thread with this name (argument 0). */
int gp_thread_end(void)
{
	GpThread *thread = gp_thread_find(driven_owner->threads, gp_argument_text(0));

	if (thread != 0)
		thread->ended = 1;
	return GP_NEXT;
}

/* Script native 676: never written; no script calls it, and one that did would wait for ever. */
int gp_unfinished_native_676(void) { return GP_AGAIN; }

/* Script native: printed its arguments, texts and values, for the developers ('speed', a value); empty in the game as it was
   sold.  gp_debug_print is another. */
int gp_debug_print_2(void) { return GP_NEXT; }

/* Start a thread for the running one's owner, at a script (a name) or a position of the running one (argument 0); the other
   arguments go to it. */
void gp_thread_spawn(GpThread *parent, ScriptOwner *owner)
{
	GpThread *thread;
	int number;

	if (gp_argument_kind(0) == ARGUMENT_NAME) {
		thread = gp_spawn_named(driven_owner, gp_argument_text(0), 0, parent);
	} else {
		thread = gp_thread_allocate(driven_owner, gp_thread->section, gp_thread->export_index, gp_script_position(0), parent);
	}
	if (thread != 0) {
		thread->other_owner = gp_thread->other_owner;
		for (number = 1; number < scriptArgumentTotal; number++)
			gp_stack_push(&thread->stack, gp_argument(number), 0);
	}
}

/* Script native: starts a thread that ends with the running one: a script (argument 0: its name or its position) with the other
   arguments. */
int gp_child_thread_start(void)
{
	gp_thread_spawn(gp_thread, 0);
	return GP_NEXT;
}

/* Script native: the same, but it ends with the thread that started the running one. */
int gp_sibling_thread_start(void)
{
	gp_thread_spawn(gp_thread->parent, 0);
	return GP_NEXT;
}

/* Script native: the same, but it lives as long as its owner. */
int gp_thread_start(void)
{
	gp_thread_spawn(0, 0);
	return GP_NEXT;
}

/* Script native: result = -1 if the thread has been woken since the last time it asked, else 0. */
int gp_was_woken(void)
{
	gp_thread->result = gp_thread->woken;
	gp_thread->woken = 0;
	return GP_NEXT;
}

/* Script native: wakes the owner's thread with this name (argument 0); result = the thread, or 0. */
int gp_thread_wake(void)
{
	GpThread *thread = gp_thread_find(driven_owner->threads, gp_argument_text(0));

	gp_thread->result = (int)thread;
	if (thread != 0)
		thread->woken = 1;
	return GP_NEXT;
}

/* Script native: waits until the thread is woken. */
int gp_wake_wait(void)
{
	if (gp_thread->woken) {
		gp_thread->woken = 0;
		return GP_NEXT;
	}
	return GP_AGAIN;
}

/* Script native: lets the thread drive another record until gp_owner_leave. */
int gp_owner_enter(void)
{
	gp_stack_push(&gp_thread->return_stack, (int)gp_thread->other_owner, 0);
	gp_thread->other_owner = (ScriptOwner *)gp_arg0;
	gp_self_pointer = (u_char *)gp_thread->other_owner + 16;
	return GP_NEXT;
}

/* Script native: goes back to the record the thread drove before gp_owner_enter. */
int gp_owner_leave(void)
{
	gp_thread->other_owner = (ScriptOwner *)gp_stack_pop(&gp_thread->return_stack);
	if (gp_thread->other_owner == 0)
		gp_self_pointer = (u_char *)gp_thread->owner + 16;
	else
		gp_self_pointer = (u_char *)gp_thread->other_owner + 16;
	return GP_NEXT;
}

/* Script native 434: never written; no script calls it. */
int gp_unfinished_native_434(void) { return GP_NEXT; }

/* Script native: calls event argument 1 of the entity in argument 0 with the arguments that follow. */
int gp_entity_call(void)
{
	int arguments[8];
	int number;

	for (number = 2; number < scriptArgumentTotal; number++)
		arguments[number - 2] = gp_argument(number);
	call_frame_push((ScriptOwner *)gp_argument(0), gp_thread->owner, gp_argument(1), arguments, scriptArgumentTotal - 2);
	return GP_NEXT;
}

/* Calls event argument 1 in the entity, its siblings and all their children, as far as their script_tag is argument 0; `count`
   arguments wait in broadcast_event_values. */
void event_broadcast(PlayerEntity *entity, int count)
{
	while (entity != 0) {
		if (entity->script_tag == gp_arg0)
			call_frame_push((ScriptOwner *)entity, gp_thread->owner, gp_arg1, broadcast_event_values, count);
		if (entity->child != 0)
			event_broadcast(entity->child, count);
		entity = entity->sibling;
	}
}

/* Script native: calls event argument 1 in every entity whose script has the tag of argument 0, with the arguments
   that follow. */
int gp_event_broadcast(void)
{
	int number;

	for (number = 2; number < scriptArgumentTotal; number++)
		broadcast_event_values[number - 2] = gp_argument(number);
	event_broadcast(MainGameData->entities, scriptArgumentTotal - 2);
	return GP_NEXT;
}

/* Script native: waits until the thread's owner is called (gp_entity_call). */
int gp_call_wait(void)
{
	if (gp_thread->owner->call_frames == 0)
		return GP_AGAIN;
	return GP_NEXT;
}

/* Script native: take the oldest call made to the thread's owner: its event into argument 0, its arguments into the others.  The call
   gives -1, or 0 when there is none. */
int gp_call_take(void)
{
	CallFrame *frame;
	int number;

	if (gp_thread->owner->call_frames == 0) {
		gp_thread->result = 0;
	} else {
		frame = call_frame_oldest(gp_thread->owner);
		gp_result_store(0, frame->event);
		for (number = 1; number < scriptArgumentTotal; number++) {
			gp_result_store(number, frame->arguments[number - 1]);
		}
		gp_thread->result = -1;
		call_frame_free(gp_thread->owner, frame);
	}
	return GP_NEXT;
}

/* The two ends of a loop; they are not in the table of natives.  This one puts away how often it runs (argument 0). */
void gp_repeat_begin(void)
{
	gp_stack_push(&gp_thread->return_stack, gp_arg0, 0);
}

/* Goes back to position argument 0 as long as there are rounds left. */
int gp_repeat_end(void)
{
	int *rounds = gp_stack_address(&gp_thread->return_stack, -1);

	return --*rounds != 0 ? -gp_arg0 : GP_NEXT;
}

/* Script native: argument 0 is 0: hide the entity's own faces; 2: free them too; 1: make them (arguments 1 to 5) and show them. */
int gp_face_set(void)
{
	PlayerEntity *entity = driven_entity;

	if (gp_argument(0) == 2) {
		entity->face_shown = 0;
		if (entity->shown_face != 0)
			heap_free_if_set(entity->shown_face);
		entity->shown_face = 0;
	}
	if (gp_argument(0) == 0)
		entity->face_shown = 0;
	if (gp_argument(0) == 1) {
		entity->shown_face = entity_faces_tint(entity, gp_argument(1), gp_argument(2), gp_argument(3), gp_argument(4), gp_argument(5));
		entity->face_shown = 1;
	}
	return GP_NEXT;
}

/* Make an entity where the driven one stands, with a script and a number for it; the call gives it. */
PlayerEntity *entity_spawn_attached(unsigned char *model, char *script, int argument)
{
	PlayerEntity *entity;
	PlayerEntity *driver = driven_entity;
	GpThread *thread;

	entity = entity_spawn(driver, model);
	entity->attach_argument = argument;
	entity->watched = driver;
	entity->position.vx = 0;
	entity->position.vy = 0;
	entity->position.vz = 0;
	entity->rotation.vx = 0;
	entity->rotation.vy = 0;
	entity->rotation.vz = 0;
	entity->home_position.vx = driver->position.vx;
	entity->home_position.vy = driver->position.vy;
	entity->home_position.vz = driver->position.vz;
	entity->think = entity_think_first;
	entity->contact_kind = 0;
	thread = gp_spawn_named(entity, script, "OBJ", 0);
	if (thread != 0)
		strncpy(thread->name, entity->model->name, 8);
	if (driver->dead)
		entity_free(entity, 0);
	gp_thread->result = (int)entity;
	return entity;
}

/* Script native: hangs a new entity on the entity: argument 0: its model, 1: its script, 2: a number for it; result = the new one. */
int gp_entity_spawn_attached(void)
{
	entity_spawn_attached(gp_argument_text(0), gp_argument_text(1), gp_arg2);
	return GP_NEXT;
}

/* Script native: the entity hangs on a joint of its parent (argument 0: not 0), or not. */
int gp_on_joint_set(void)
{
	driven_entity->on_joint = gp_arg0;
	return GP_NEXT;
}

/* Script native: the entity becomes the gun (argument 2 is 0) or the vehicle of the entity in argument 0, on its joint
   argument 1. */
int gp_joint_link(void)
{
	PlayerEntity *entity = (PlayerEntity *)gp_arg0;

	if (gp_arg2 == 0) {
		entity->gun_joint = gp_arg1;
		entity->gun = driven_entity;
	} else {
		entity->vehicle_joint = gp_arg1;
		entity->vehicle = driven_entity;
	}
	driven_entity->on_joint = gp_arg0;
	return GP_NEXT;
}

/* Script native: result = a random number below argument 0. */
int gp_random(void)
{
	if (gp_arg0 == 0)
		gp_thread->result = 0;
	else
		gp_thread->result = rand() % gp_arg0;
	return GP_NEXT;
}

/* A new array for the scripts, cleared; its number is the next one. */
ScriptArray *script_array_allocate(int count)
{
	ScriptArray *array = heap_allocate_array(count * 4 + 16, 1);

	array->next = script_array_list;
	if (script_array_list != 0)
		script_array_list->previous = array;
	script_array_list = array;
	array->count = count;
	array->number = script_array_next_number++;
	return array;
}

/* Takes an array out of the list and frees it. */
void script_array_free(ScriptArray *array)
{
	if (array->next != 0)
		array->next->previous = array->previous;
	if (array->previous != 0)
		array->previous->next = array->next;
	else
		script_array_list = array->next;
	heap_free_if_set(array);
}

/* The scripts' array with this number, or 0. */
ScriptArray *script_array_find(int number)
{
	ScriptArray *array;

	for (array = script_array_list; array != 0; array = array->next)
		if (array->number == number)
			return array;
	return 0;
}

/* Script native: makes an array of argument 0 values; result = its number. */
int gp_array_allocate(void)
{
	gp_thread->result = script_array_allocate(gp_arg0)->number;
	return GP_NEXT;
}

/* Script native: frees the array argument 0. */
int gp_array_free(void)
{
	ScriptArray *array = script_array_find(gp_arg0);

	if (array != 0)
		script_array_free(array);
	return GP_NEXT;
}

int player_death_kind = 0;	/* how the player died, one bit each (player_death_show); 0: the player lives */

/* Script native: result = value argument 1 of the array argument 0. */
int gp_array_get(void)
{
	ScriptArray *array = script_array_find(gp_arg0);

	if (array == 0)
		return GP_NEXT;
	gp_thread->result = array->values[gp_arg1];
	return GP_NEXT;
}

/* Script native: result = the address of value argument 1 of the array argument 0. */
int gp_array_address(void)
{
	ScriptArray *array = script_array_find(gp_arg0);

	if (array == 0)
		return GP_NEXT;
	gp_thread->result = (int)&array->values[gp_arg1];
	return GP_NEXT;
}

/* Script native: writes arguments 2 and on into the array argument 0, from its value argument 1 on. */
int gp_array_set(void)
{
	ScriptArray *array = script_array_find(gp_arg0);
	int number;

	if (array != 0) {
		for (number = 2; number < scriptArgumentTotal; number++)
			array->values[gp_arg1 + number - 2] = gp_argument(number);
	}
	return GP_NEXT;
}

/* Makes a variable of a level (0: of the first one loaded) that is kept in the saved game: argument 0: its name, 1: its place in the
   array of that name, 2: its value.  Every owner gets an event. */
void level_variable_declare(LevelNode *level)
{
	gp_event_post(0, EVENT_LEVEL_VARIABLE, gp_arg2);
	if (level == 0)
		level = first_of_levels;
	saved_variable_register((VariableName *)gp_argument_text(0), level->number, gp_arg1, gp_arg2);
}

/* Gives a variable of a level the value argument 2; result = its record, 0: there is none. */
void level_variable_set(LevelNode *level)
{
	SavedVariable *record;

	if (level == 0)
		level = first_of_levels;
	record = saved_variable_find((VariableName *)gp_argument_text(0), level->number, gp_arg1);
	gp_thread->result = (int)record;
	if (record != 0) {
		record->value = gp_arg2;
		gp_event_post(0, EVENT_LEVEL_VARIABLE, gp_arg2);
	}
}

/* Puts the value of a variable of a level into argument 2; result = its record, 0: there is none. */
void level_variable_get(LevelNode *level)
{
	SavedVariable *record;

	if (level == 0)
		level = first_of_levels;
	record = saved_variable_find((VariableName *)gp_argument_text(0), level->number, gp_arg1);
	gp_thread->result = (int)record;
	if (record != 0) {
		gp_result_store(2, record->value)
	}
}

/* Forgets a variable of a level; result = the record it had, or 0. */
void level_variable_clear(LevelNode *level)
{
	SavedVariable *record;

	if (level == 0)
		level = first_of_levels;
	record = saved_variable_find((VariableName *)gp_argument_text(0), level->number, gp_arg1);
	gp_thread->result = (int)record;
	saved_variable_clear(record);
}

/* Script native: makes a variable of the level the entity belongs to (level_variable_declare has the arguments). */
int gp_own_level_variable_declare(void)
{
	level_variable_declare(driven_entity->level);
	return GP_NEXT;
}

/* Script native: forgets a variable of the level the entity belongs to. */
int gp_own_level_variable_clear(void)
{
	level_variable_clear(driven_entity->level);
	return GP_NEXT;
}

/* Script native: reads a variable of the level the entity belongs to. */
int gp_own_level_variable_get(void)
{
	level_variable_get(driven_entity->level);
	return GP_NEXT;
}

/* Script native: sets a variable of the level the entity belongs to. */
int gp_own_level_variable_set(void)
{
	level_variable_set(driven_entity->level);
	return GP_NEXT;
}

/* Script native: makes a variable of the level the faces are in. */
int gp_faces_level_variable_declare(void)
{
	level_variable_declare(driven_faces->level);
	return GP_NEXT;
}

/* Script native: forgets a variable of the level the faces are in. */
int gp_faces_level_variable_clear(void)
{
	level_variable_clear(driven_faces->level);
	return GP_NEXT;
}

/* Script native: reads a variable of the level the faces are in. */
int gp_faces_level_variable_get(void)
{
	level_variable_get(driven_faces->level);
	return GP_NEXT;
}

/* Script native: sets a variable of the level the faces are in. */
int gp_faces_level_variable_set(void)
{
	level_variable_set(driven_faces->level);
	return GP_NEXT;
}

/* Script native of a level: reads one of its variables. */
int gp_level_variable_get(void)
{
	level_variable_get(driven_level);
	return GP_NEXT;
}

/* Script native of a level: sets one of its variables. */
int gp_level_variable_set(void)
{
	level_variable_set(driven_level);
	return GP_NEXT;
}

/* Suspends a list of threads and all they started, except the one that runs. */
void gp_threads_suspend(GpThread *thread)
{
	while (thread != 0) {
		if (gp_thread != thread)
			thread->suspended++;
		if (thread->children != 0)
			gp_threads_suspend(thread->children);
		thread = thread->older;
	}
}

/* Resumes a list of threads and all they started, except the one that runs. */
void gp_threads_resume(GpThread *thread)
{
	while (thread != 0) {
		if (gp_thread != thread)
			thread->suspended--;
		if (thread->suspended < 0)
			thread->suspended = 0;
		if (thread->children != 0)
			gp_threads_resume(thread->children);
		thread = thread->older;
	}
}

/* Suspends an owner's bindings, except those of one event; mark: bindings_resume knows them by it. */
void bindings_suspend(EventBinding *binding, int except_event, int mark)
{
	for (; binding != 0; binding = binding->next) {
		if (binding->event != except_event)
			binding->suspended++;
		if (mark == 1)
			binding->started = 1;
	}
}

/* Takes bindings_suspend back. */
void bindings_resume(EventBinding *binding)
{
	for (; binding != 0; binding = binding->next) {
		binding->started = 0;
		if (--binding->suspended < 0)
			binding->suspended = 0;
	}
}

/* Script native: suspends the owner's other threads and all it does on events. */
int gp_owner_suspend(void)
{
	gp_threads_suspend(driven_owner->threads);
	bindings_suspend(driven_owner->bindings, 0, scriptArgumentTotal == 1 ? gp_arg0 : 0);
	return GP_NEXT;
}

/* Script native: suspends only what the owner does on events; its threads go on. */
int gp_bindings_suspend(void)
{
	bindings_suspend(driven_owner->bindings, 0, scriptArgumentTotal == 1 ? gp_arg0 : 0);
	return GP_NEXT;
}

/* Script native: the same, but the owner still answers EVENT_GONE. */
int gp_bindings_suspend_except_43(void)
{
	bindings_suspend(driven_owner->bindings, EVENT_GONE, scriptArgumentTotal == 1 ? gp_arg0 : 0);
	return GP_NEXT;
}

/* Script native: takes gp_bindings_suspend back. */
int gp_bindings_resume(void)
{
	bindings_resume(driven_owner->bindings);
	return GP_NEXT;
}

/* Script native: suspends the owner's other threads and all it does on events, except on EVENT_GONE. */
int gp_owner_suspend_except_43(void)
{
	gp_threads_suspend(driven_owner->threads);
	bindings_suspend(driven_owner->bindings, EVENT_GONE, scriptArgumentTotal == 1 ? gp_arg0 : 0);
	return GP_NEXT;
}

/* Script native: takes gp_owner_suspend back. */
int gp_owner_resume(void)
{
	gp_threads_resume(driven_owner->threads);
	bindings_resume(driven_owner->bindings);
	return GP_NEXT;
}

/* Script native: suspends the owner's thread with this name. */
int gp_thread_suspend(void)
{
	GpThread *thread = gp_thread_find(driven_owner->threads, gp_argument_text(0));

	if (thread != 0)
		thread->suspended++;
	return GP_NEXT;
}

/* Script native: takes gp_thread_suspend back. */
int gp_thread_resume(void)
{
	GpThread *thread = gp_thread_find(driven_owner->threads, gp_argument_text(0));

	if (thread != 0 && --thread->suspended < 0)
		thread->suspended = 0;
	return GP_NEXT;
}

/* Script native: whatever the script drives does nothing more on an event (argument 0): all its bindings to it are freed, or only
   those to a position (argument 1). */
int gp_unbind(void)
{
	EventBinding *binding, *next;
	int event, position;

	event = gp_argument(0);
	if (event > 65535)
		binding = global_bindings;
	else
		binding = driven_owner->bindings;
	if (scriptArgumentTotal == 1) {
		position = 0;
	} else {
		position = gp_argument(1);
		if (position < COMMON_POSITION)
			position -= gp_thread->section->exports[gp_thread->export_index].position;
	}
	for (; binding != 0; binding = next) {
		next = event > 65535 ? binding->next_global : binding->next;
		if ((position == 0 || (position == binding->position && gp_thread->section == binding->section))
		    && event == binding->event && driven_owner == binding->owner)
			gp_binding_free(binding);
	}
	return GP_NEXT;
}

/* The owner does nothing any more, except on this event. */
void bindings_free_except(ScriptOwner *owner, int event)
{
	EventBinding *binding, *next;

	for (binding = owner->bindings; binding != 0; binding = next) {
		next = binding->next;
		if (binding->event != event)
			gp_binding_free(binding);
	}
}

/* Script native: the owner does nothing on events any more. */
int gp_bindings_free(void)
{
	bindings_free_except(driven_owner, 0);
	return GP_NEXT;
}

/* Script native: the same, but it still answers EVENT_GONE. */
int gp_bindings_free_except_43(void)
{
	bindings_free_except(driven_owner, EVENT_GONE);
	return GP_NEXT;
}

/* Script native: ends the owner's other threads. */
int gp_other_threads_end(void)
{
	GpThread *thread, *older;

	for (thread = gp_thread->owner->threads; thread != 0; thread = older) {
		older = thread->older;
		if (thread != gp_thread)
			thread->ended = 1;
	}
	return GP_NEXT;
}

/* Script native: how strongly the pad shakes.  The game only keeps it (pad_setup_value_set): nothing makes the pad shake. */
int gp_pad_vibration_set(void)
{
	pad_setup_value_set(gp_arg0);
	return GP_NEXT;
}

/* Script native: shakes the camera, less every frame, from argument 0 on. */
int gp_camera_shake_set(void)
{
	camera_shake = gp_arg0;
	return GP_NEXT;
}

/* Script native: result = -1 if the entity's model is a solid one, else 0. */
int gp_is_solid(void)
{
	gp_thread->result = 0;
	if (driven_entity->model != 0 && driven_entity->model->solid != 0)
		gp_thread->result = -1;
	return GP_NEXT;
}

/* Script natives that were never written; the script "blonull" calls the first, nothing the others. */
int gp_unfinished_native_90(void) { return GP_NEXT; }
int gp_unfinished_native_535(void) {}
int gp_unfinished_native_568(void) {}
int gp_unfinished_native_502(void) {}

/* Script native: sends EVENT_CALL to every owner; the game keeps where the entity that called is. */
int gp_call_all(void)
{
	MainGameData->caller_position = driven_entity->position;
	gp_event_post(driven_entity, EVENT_CALL, 0);
	return GP_NEXT;
}

/* Script native: result = the square of the distance to the entity that last called everybody (gp_call_all). */
int gp_caller_distance_squared(void)
{
	gp_thread->result = (driven_entity->position.vx - MainGameData->caller_position.vx) * (driven_entity->position.vx - MainGameData->caller_position.vx);
	gp_thread->result += (driven_entity->position.vy - MainGameData->caller_position.vy) * (driven_entity->position.vy - MainGameData->caller_position.vy);
	gp_thread->result += (driven_entity->position.vz - MainGameData->caller_position.vz) * (driven_entity->position.vz - MainGameData->caller_position.vz);
	return GP_NEXT;
}

/* Script native: result = the game's state, for gp_owner_enter. */
int gp_game_get(void)
{
	gp_thread->result = (int)MainGameData;
	return GP_NEXT;
}

/* Script native: the colour of the entity's own light: red, green, blue. */
int gp_light_colour_set(void)
{
	driven_entity->light_red = gp_arg0;
	driven_entity->light_green = gp_arg1;
	driven_entity->light_blue = gp_arg2;
	return GP_NEXT;
}

/* Script native: result = the first living entity with the model of this name (argument 0), or 0. */
int gp_entity_by_model_get(void)
{
	PlayerEntity *entity;

	for (entity = MainGameData->active_entities; entity != 0; entity = entity->next_active) {
		if (entity->model != 0 && entity->dead == 0
		    && strcmp(entity->model->name, gp_argument_text(0)) == 0) {
			gp_thread->result = (int)entity;
			return GP_NEXT;
		}
	}
	gp_thread->result = 0;
	return GP_NEXT;
}

/* Script native: the entity gets event argument 0, with the other arguments. */
int gp_event_send(void)
{
	int values[16];
	int number;

	for (number = 1; number < scriptArgumentTotal; number++)
		values[number - 1] = gp_argument(number);
	gp_event_send_arguments(&driven_entity->scripts, gp_arg0, scriptArgumentTotal - 1, values);
	return GP_NEXT;
}

/* Script native: result = the number in the name of the entity's model (entity_info_number). */
int gp_model_number(void)
{
	gp_thread->result = entity_info_number(driven_entity);
	return GP_NEXT;
}

/* Script native: result = how many markers of the level belong to the entity's solid model, 0 without one. */
int gp_model_marker_count_get(void)
{
	gp_thread->result = 0;
	if (driven_entity != 0 && driven_entity->model != 0 && driven_entity->model->solid != 0)
		gp_thread->result = driven_entity->model->solid->marker_count;
	return GP_NEXT;
}

/* Script native: gives the place of a marker of the level, counted from the first one of the entity's model, to the variables
   1, 2, 3.  The result is -1 when there is one. */
int gp_model_marker_get(void)
{
	int marker = gp_arg0;

	gp_thread->result = 0;
	if (driven_entity != 0 && driven_entity->model != 0 && driven_entity->model->solid != 0) {
		marker += driven_entity->model->solid->first_marker;
		gp_result_store(1, driven_entity->level->markers[marker].vx)
		gp_result_store(2, driven_entity->level->markers[marker].vy)
		gp_result_store(3, driven_entity->level->markers[marker].vz)
		gp_thread->result = -1;
	}
	return GP_NEXT;
}

/* Script native: takes health (argument 0) from the player.  One who dies of it gets EVENT_KILLED and the script argument 1 names,
   but neither without an argument 1; one who lives, EVENT_HIT. */
int gp_player_hurt(void)
{
	PlayerEntity *player = MainGameData->player;
	GpThread *thread;

	if (player != 0) {
		player->health -= gp_argument(0);
		if (player->health <= 0) {
			player->health = -gp_argument(0);
			if (scriptArgumentTotal >= 2) {
				gp_event_post(player, EVENT_KILLED, 0);
				thread = gp_spawn_named(player, gp_argument_text(1), "OBJ", 0);
				if (thread != 0)
					gp_thread_arguments_push(thread, 1, gp_argument(0));
			}
		} else {
			gp_event_post(player, EVENT_HIT, 0);
		}
	}
	return GP_NEXT;
}

/* Script native: the entity leaves the one it is part of and stays where it is in the level. */
int gp_parent_leave(void)
{
	MATRIX pose;
	SVECTOR place;
	long flag;

	if (driven_entity->parent != 0) {
		entity_joint_matrix(driven_entity->parent, &pose, 0);
		PushMatrix();
		SetRotMatrix(&pose);
		SetTransMatrix(&pose);
		place.vx = driven_entity->position.vx;
		place.vy = driven_entity->position.vy;
		place.vz = driven_entity->position.vz;
		RotTrans(&place, &driven_entity->position, &flag);
		PopMatrix();
		driven_entity->rotation.vx += driven_entity->parent->rotation.vx;
		driven_entity->rotation.vy += driven_entity->parent->rotation.vy;
		driven_entity->rotation.vz += driven_entity->parent->rotation.vz;
		if (driven_entity->sibling != 0)
			driven_entity->sibling->previous_sibling = driven_entity->previous_sibling;
		if (driven_entity->previous_sibling != 0)
			driven_entity->previous_sibling->sibling = driven_entity->sibling;
		else
			driven_entity->parent->child = driven_entity->sibling;
		driven_entity->parent = 0;
		driven_entity->previous_sibling = 0;
		if ((driven_entity->sibling = MainGameData->entities) != 0)
			MainGameData->entities->previous_sibling = driven_entity;
		MainGameData->entities = driven_entity;
	}
	return GP_NEXT;
}

/* Script native: result = the model of the name argument 0 points to, or 0. */
int gp_model_find(void)
{
	gp_thread->result = (int)named_node_lookup((char *)gp_arg0);
	return GP_NEXT;
}

/* Script native: throws the script file with this name out. */
int gp_module_unload(void)
{
	ScriptModule *module = gp_module_find(gp_argument_text(0));

	if (module != 0) {
		if (gp_thread->section->module == module) {
			script_error_unfinished();
			error_report("Unable to remove module from own thread\n");
		}
		gp_module_release(module);
	}
	return GP_NEXT;
}

/* Script native: printed its arguments, texts and values, for the developers ('WP ERR!', a value, ' max=', a value); empty in the
   game as it was sold. */
int gp_debug_print(void) { return GP_NEXT; }

/* The shared object of this name and argument, or 0. */
ScriptObject *shared_object_find(char *name, int argument)
{
	ScriptObject *object;

	for (object = MainGameData->objects; object != 0; object = object->next)
		if (object->argument == argument && strcmp(object->name, name) == 0)
			return object;
	return 0;
}

/* Frees a shared object with its scripts; a busy one only gets EVENT_KILLED. */
void shared_object_free(ScriptObject *object)
{
	if (object->busy) {
		gp_event_post(object, EVENT_KILLED, 0);
		return;
	}
	gp_owner_end(&object->scripts);
	if (object->users != 0) {
		debug_hook();
		script_error_unfinished();
	}
	if (object->next != 0)
		object->next->previous = object->previous;
	if (object->previous != 0)
		object->previous->next = object->next;
	else
		MainGameData->objects = object->next;
	heap_free_if_set(object);
}

/* An entity takes the shared object of this name and number, a new one with its script when there is none yet.  The call gives -1
   for a new one. */
ScriptObject *shared_object_take(char *name, int argument, PlayerEntity *entity, char *script)
{
	if (entity->object != 0)
		return entity->object;
	entity->object = shared_object_find(name, argument);
	if (entity->object == 0) {
		entity->object = heap_allocate_array(sizeof(ScriptObject), 1);
		strncpy(entity->object->name, name, 8);
		entity->object->argument = argument;
		if ((entity->object->next = MainGameData->objects) != 0)
			entity->object->next->previous = entity->object;
		MainGameData->objects = entity->object;
		entity->object->game = MainGameData;
		if (script != 0 && *script != 0)
			gp_spawn_named(entity->object, script, "COMMON", 0);
		gp_thread->result = -1;
	} else {
		gp_thread->result = 0;
	}
	if ((entity->next_object_user = entity->object->users) != 0)
		entity->next_object_user->previous_object_user = entity;
	entity->object->users = entity;
	return entity->object;
}

/* Takes an entity off the users of its shared object, which is freed with its last user. */
void shared_object_leave(PlayerEntity *entity)
{
	if (entity->object != 0) {
		if (entity->next_object_user != 0)
			entity->next_object_user->previous_object_user = entity->previous_object_user;
		if (entity->previous_object_user != 0)
			entity->previous_object_user->next_object_user = entity->next_object_user;
		else
			entity->object->users = entity->next_object_user;
		if (entity->object->users == 0)
			shared_object_free(entity->object);
		entity->object = 0;
	}
}

/* Script native: the entity lets go of its shared object. */
int gp_shared_object_leave(void)
{
	shared_object_leave(driven_entity);
	return GP_NEXT;
}

/* Script native: the entity takes the shared object of a name (argument 0) and a number (1); argument 2: the script of a new one.
   Result = the object. */
int gp_shared_object_take(void)
{
	gp_thread->result = (int)shared_object_take(gp_argument_text(0), gp_arg1, driven_entity, gp_argument_text(2));
	return GP_NEXT;
}

/* Script native: frees the shared object the script drives. */
int gp_object_free(void)
{
	driven_object->busy = 0;
	shared_object_free(driven_object);
	return GP_NEXT;
}

/* Script native: puts the player back into the game after a death (player_death_show). */
int gp_player_state_reset(void)
{
	player_state_reset(player_death_kind);
	player_death_kind = 0;
	return GP_NEXT;
}

/* Shows that the player died, once: a skull closes over the screen, whose script puts the player back (gp_player_state_reset), and
   the lives that are left are drawn.  kind: DEATH_SQUASHED ... */
void player_death_show(int kind)
{
	if (player_death_kind == 0) {
		player_death_kind = kind;
		gp_spawn_named(MainGameData->player, "makskul", "OBJ", 0);
		gp_spawn_named(MainGameData, "drawmen", "GLOBAL", 0);
	}
}

/* Script native: draw a yellow rectangle over the screen at a depth (argument 0). */
int gp_yellow_screen_draw(void)
{
	POLY_F4 *polygon = (POLY_F4 *)NextPrimitive;

	setPolyF4((POLY_F4 *)NextPrimitive);
	setXYWH(polygon, 0, 0, 512, 256);
	NextPrimitive += sizeof(POLY_F4);
	setRGB0(polygon, 128, 128, 0);
	addPrim(FrameOt + gp_argument(0), polygon);
	return GP_NEXT;
}

/* Script native: draws the vertices of the model of this name (argument 0) in place of the entity's own; "" ends it. */
int gp_second_model_set(void)
{
	Model *model;

	if (driven_entity->second_model != 0)
		driven_entity->second_model->users--;
	if (strcmp(gp_argument_text(0), "") == 0) {
		driven_entity->second_model = 0;
	} else {
		model = named_node_lookup(gp_argument_text(0));
		driven_entity->second_model = model;
		if (model != 0)
			model->users++;
	}
	return GP_NEXT;
}

/* Script native: result = is the player standing? */
int gp_player_standing_get(void)
{
	gp_thread->result = player_standing;
	return GP_NEXT;
}

/* Script native: load a section (argument 1) of a script file (argument 0; an empty name: the running one's); argument 2: it goes when nothing uses it.  The
   thread waits until it is there. */
int gp_section_request(void)
{
	char *module_name;
	ScriptSection *section;

	module_name = gp_thread->section->module->name;
	if (gp_argument_text(0)[0] != 0)
		module_name = gp_argument_text(0);
	section = gp_module_load(module_name, gp_argument_text(1));
	if (section == 0) {
		script_error_unfinished();
		error_report("Module or section doesn't exist!\n");
	}
	section->goes = gp_argument(2);
	if (section->loaded)
		return GP_NEXT;
	return GP_AGAIN;
}

/* Script native: frees what a section has in memory; argument 0: its file (none: the thread's own), 1: its name. */
int gp_section_release(void)
{
	char *file = gp_thread->section->module->name;
	ScriptSection *section;

	if (gp_argument_text(0)[0] != 0)
		file = gp_argument_text(0);
	section = gp_section_find(file, gp_argument_text(1));
	if (section != 0)
		gp_section_data_free(section);
	return GP_NEXT;
}

/* Script native: result = not 0 when a script of this name (argument 0) is loaded. */
int gp_script_find(void)
{
	gp_thread->result = (int)gp_export_lookup(gp_argument_text(0));
	return GP_NEXT;
}

/* Script natives that were never written; no script calls them. */
int gp_unfinished_native_478(void) { return GP_NEXT; }
int gp_unfinished_native_479(void) { return GP_NEXT; }
int gp_unfinished_native_477(void) { return GP_NEXT; }

/* Script native: from now on the pause menu offers the way back to the hub.  FORT1's script calls it when the boss is dead. */
int gp_hub_return_open(void)
{
	mailbox->hub_return_open = 1;
	return GP_NEXT;
}

/* Script native: turns the cheats of argument 0 on (one bit each). */
int gp_cheats_set(void)
{
	mailbox->cheats |= gp_arg0;
	return GP_NEXT;
}

/* Script native: result = are all the cheats of argument 0 on? */
int gp_cheats_test(void)
{
	gp_thread->result = (mailbox->cheats & gp_arg0) == gp_arg0;
	return GP_NEXT;
}

/* Script native: result = was bit argument 0 set before?  It is now; the 32 bits last until the game is started again. */
int gp_once_flag_set(void)
{
	gp_thread->result = 1;
	if (gp_arg0 >= 32)
		return GP_NEXT;
	gp_thread->result = mailbox->once_flags & 1 << gp_arg0;
	mailbox->once_flags |= 1 << gp_arg0;
	return GP_NEXT;
}

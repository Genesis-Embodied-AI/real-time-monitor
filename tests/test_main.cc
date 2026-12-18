#include "test_helpers.h"

bool test_file_sink();
bool test_local_socket();
bool test_io_factory();
bool test_connect_probe();
bool test_tcp();
bool test_empty_data();
bool test_truncated_data();
bool test_corrupted_data();
bool test_period_updates();
bool test_unknown_command_stop();
bool test_save_metadata_reports_failure();
bool test_truncated_header();

bool test_blackbox_no_trigger();
bool test_blackbox_trigger();
bool test_blackbox_multiple_triggers();
bool test_blackbox_retrigger_extends();
bool test_blackbox_backward_compat();
bool test_blackbox_file_header();
bool test_blackbox_period_change_before_trigger();

bool test_probe_drops_whole_pairs();
bool test_probe_partial_writes();
bool test_probe_never_blocks_on_a_stalled_recorder();
bool test_probe_buffers_the_declared_duration();
bool test_probe_recovers_after_a_stall();
bool test_probe_reference_bounds();
bool test_probe_ring_wraps();
bool test_probe_survives_a_full_queue();
bool test_ring_wraps_around();
bool test_recorder_ignores_dropped_samples();

bool test_probe_uuid();
bool test_recording_keeps_uuid();
bool test_blackbox_snippets_share_uuid();

bool test_pyramid_extrema();
bool test_pyramid_keeps_outliers();
bool test_pyramid_visible_range();
bool test_pyramid_envelope();


int main()
{
    TestCase tests[] =
    {
        {"file_sink",                  test_file_sink},
        {"local_socket",               test_local_socket},
        {"io_factory",                 test_io_factory},
        {"connect_probe",              test_connect_probe},
        {"tcp",                        test_tcp},
        {"empty_data",                 test_empty_data},
        {"truncated_data",             test_truncated_data},
        {"corrupted_data",             test_corrupted_data},
        {"period_updates",             test_period_updates},
        {"unknown_command_stop",       test_unknown_command_stop},
        {"save_metadata_failure",      test_save_metadata_reports_failure},
        {"truncated_header",           test_truncated_header},
        {"blackbox_no_trigger",        test_blackbox_no_trigger},
        {"blackbox_trigger",           test_blackbox_trigger},
        {"blackbox_multiple_triggers", test_blackbox_multiple_triggers},
        {"blackbox_retrigger_extends", test_blackbox_retrigger_extends},
        {"blackbox_backward_compat",   test_blackbox_backward_compat},
        {"blackbox_file_header",       test_blackbox_file_header},
        {"blackbox_period_change",     test_blackbox_period_change_before_trigger},
        {"probe_drops_whole_pairs",    test_probe_drops_whole_pairs},
        {"probe_partial_writes",       test_probe_partial_writes},
        {"probe_never_blocks",         test_probe_never_blocks_on_a_stalled_recorder},
        {"probe_buffered_duration",    test_probe_buffers_the_declared_duration},
        {"probe_recovers",             test_probe_recovers_after_a_stall},
        {"probe_reference_bounds",     test_probe_reference_bounds},
        {"probe_ring_wraps",           test_probe_ring_wraps},
        {"probe_full_queue",           test_probe_survives_a_full_queue},
        {"ring_wraps_around",          test_ring_wraps_around},
        {"recorder_ignores_drops",     test_recorder_ignores_dropped_samples},
        {"probe_uuid",                 test_probe_uuid},
        {"recording_keeps_uuid",       test_recording_keeps_uuid},
        {"blackbox_snippets_share_uuid", test_blackbox_snippets_share_uuid},
        {"pyramid_extrema",            test_pyramid_extrema},
        {"pyramid_keeps_outliers",     test_pyramid_keeps_outliers},
        {"pyramid_visible_range",      test_pyramid_visible_range},
        {"pyramid_envelope",           test_pyramid_envelope},
    };

    return run_tests(tests, std::size(tests));
}

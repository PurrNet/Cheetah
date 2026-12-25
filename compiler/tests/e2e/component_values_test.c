#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static bool text_is(const purr_world *w, const purr_list words, const char *expected)
{
    const purr_text *word = purr_list_read(&w->heap, words, 0, sizeof *word);
    const purr_str s = word ? purr_text_read(&w->heap, *word) : PURR_STR_EMPTY;
    return s.bytes == (int32_t)strlen(expected) && memcmp(s.ptr, expected, (size_t)s.bytes) == 0;
}

PURR_TEST(component_values_capture_owned_payloads_and_preserve_order)
{
    purr_world w = {0}, copy = {0}, restored = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    PURR_CHECK(w.Checks.order == 12 && w.Checks.commandTotal == 17 && w.Checks.eventTotal == 2);
    const Item made = purr_get_Item(&w, w.Checks.made);
    const Item added = purr_get_Item(&w, w.Checks.added);
    const Item loaded = purr_get_Item(&w, w.Checks.loaded);
    PURR_CHECK(made.number == 42 && text_is(&w, made.words, "original"));
    PURR_CHECK(added.number == 99 && text_is(&w, added.words, "changed"));
    PURR_CHECK(loaded.number == 99 && text_is(&w, loaded.words, "changed"));
    PURR_CHECK(purr_get_Item(&w, w.Checks.prefabbed).number == 99
               && text_is(&w, purr_get_Item(&w, w.Checks.prefabbed).words, "changed"));
    PURR_CHECK(purr_get_Item(&w, w.Checks.prefabLoaded).number == 99
               && text_is(&w, purr_get_Item(&w, w.Checks.prefabLoaded).words, "changed"));
    PURR_CHECK(purr_get_Extra(&w, w.Checks.made).number == 13);
    PURR_CHECK(purr_get_Item(&w, w.Checks.ordered).number == 1);
    PURR_CHECK(purr_get_Other(&w, w.Checks.ordered).number == 12);
    purr_world_copy(&copy, &w);
    const uint32_t size = purr_world_pack(&w, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL && purr_world_pack(&w, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&restored, bytes, size));
    free(bytes);
    for (int i = 0; i < 3; i++) {
        purr_world_tick(&w); purr_world_tick(&copy); purr_world_tick(&restored);
        PURR_CHECK(purr_world_hash(&w) == purr_world_hash(&copy));
        PURR_CHECK(purr_world_hash(&w) == purr_world_hash(&restored));
    }
    purr_world_free(&restored); purr_world_free(&copy); purr_world_free(&w);
}

PURR_TEST(component_values_spawn_local_entities_from_values)
{
    purr_world w = {0}; purr_local local = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    purr_local_init(&local);
    purr_views views = {0};
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    const purr_local_component_Picture value = purr_get_purr_local_component_Picture(&local, local.Images.made);
    PURR_CHECK(value.number == 5 && purr_list_count(value.words) == 1);
    PURR_CHECK(local.Images.notices == 1 && local.Images.seen == 7 && local.Images.tags == 3);
    purr_local_free(&local); purr_world_free(&w);
}

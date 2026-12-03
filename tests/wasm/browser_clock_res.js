/**
 * The wasm tests run in Node, where performance.now() reports nanosecond resolution. Browsers
 * coarsen it to 1 us, so clock_getres says 1000 ns there; this makes Node say the same, so a test
 * catches code that takes the clock's resolution for its unit (base/clock_posix.cpp).
 */
addToLibrary({
  emscripten_get_now_res: () => 1000,
});

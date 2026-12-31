# Calls in calls that leave out a default, name an argument or call a function a value holds, 60 deep: compiled in well under a
# second. Code that goes through what a call wrote and what the checker made of it both (`written_in_args` and
# `receiver_in_args`, compiler/src/find.h) doubles its work a level, and would not be done in a thousand years.
#
#   cmake -DPURRC=<purrc> -DOUT=<folder> -P nested_calls.cmake
file(MAKE_DIRECTORY "${OUT}")
string(REPEAT "Left(" 60 left)
string(REPEAT "Named(a: " 60 named)
string(REPEAT ")" 60 end)
string(REPEAT "Wrap(" 60 wrap)
string(REPEAT ").each(0)" 60 held)
file(WRITE "${OUT}/nested_calls.purr" "scene Main { }
component Unit { int n; List<int> marks; List<int> more; }
event(EarlySpawned) Setup(with Main) { Spawn(Unit); }
int Left(int a, int b = 0) { return a + b; }
int Named(int b = 0, int a = 1) { return a + b; }
struct Held { Func<int, int> each; }
int Same(int n) { return n; }
Held Wrap(int n) { return Held { each = Same }; }

[Tick]
system Unit_Left(mut Unit unit) { unit.n = ${left}unit.marks.count${end}; }
[Tick]
system Unit_Named(mut Unit unit) { unit.n += ${named}unit.marks.count${end}; }
view Unit_Held(Unit unit) { Debug.Log($\"{${wrap}unit.n${held}}\"); }
[Tick]
system Unit_Edited(Unit unit, mut World world)
{
    world.Edit<Unit>(this, it) { it.n += 1; }
    world.Edit<Unit>(this, it) { it.n += ${left}it.more.count${end}; }
}
// plain values: 
")
execute_process(COMMAND "${PURRC}" "${OUT}/nested_calls.purr" -o "${OUT}" TIMEOUT 10 RESULT_VARIABLE status OUTPUT_VARIABLE said ERROR_VARIABLE said)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "purrc ended with ${status}:\n${said}")
endif()

# The Box2D package with its Weigh system taken out, for weigh_cost's build without it: IN's text with the system's
# head made a function's, which nothing calls, written to OUT. A package whose Weigh reads otherwise is an error that
# says to change this with it.
file(READ "${IN}" text)
set(head "[Stage(PhysicsStages.Step, 19)]\nsystem Weigh(Body body, Weight weight, mut Physics physics)")
string(FIND "${text}" "${head}" at)
if(at LESS 0)
    message(FATAL_ERROR "${IN} has no `${head}`: change packages/box2d/test/weigh_cost_without.cmake with it")
endif()
string(REPLACE "${head}" "void Weigh(Body body, Weight weight, mut Physics physics)" text "${text}")
file(WRITE "${OUT}" "${text}")

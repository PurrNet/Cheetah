# The editor's build of a Unity project with a PurrAnimator on a fresh Library (tests/unity_animators/project, with
# no Library/Purr/animators), whose code doesn't build (as a game's that reaches the fighter's Animated doesn't, while
# the controller isn't exported and so the fighter has none): the build fails and still lists the controller where the
# editor reads the list (Library/Purr/meshes/wanted.txt, UNITY_MESHES_WANTED), so the editor exports it and builds again.
# A list left only beside the declarations' build (declared/meshes/wanted.txt) would never be exported, and the game
# would never build.
#
#   cmake -DPURR=<an installed purr> -DSOURCE=<repository> -DWORK=<scratch folder> -P unity_fresh_animators_test.cmake

file(REMOVE_RECURSE "${WORK}")
file(COPY "${SOURCE}/compiler/cli/tests/unity_animators/project/" DESTINATION "${WORK}/project")
file(REMOVE_RECURSE "${WORK}/project/Library/Purr/animators")
file(WRITE "${WORK}/project/Assets/Game.purr" "scene Main { }\nsystem Broken() { Missing(); }\n")

execute_process(COMMAND "${PURR}" unity Assets -o Library/Purr --assets Assets --dev
    WORKING_DIRECTORY "${WORK}/project" RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(code EQUAL 0)
    message(FATAL_ERROR "purr unity built a game whose code calls a function nobody wrote:\n${out}${err}")
endif()
set(wanted "${WORK}/project/Library/Purr/meshes/wanted.txt")
if(NOT EXISTS "${wanted}")
    message(FATAL_ERROR "purr unity (${code}) on a fresh Library left no ${wanted}, so the editor would never export the "
                        "fighter's controller:\n${out}${err}")
endif()
file(READ "${wanted}" list)
string(FIND "${list}" "a41e0000000000000000000000000001 9100000 animator" at)
if(at EQUAL -1)
    message(FATAL_ERROR "the wanted list should name the fighter's controller as an animator. It is:\n${list}\n${out}${err}")
endif()

# A missing model can stop the asset bake itself, even for declarations. The field below names the
# component added to the model instance and cannot resolve until the editor exports the hierarchy.
set(assets "${WORK}/project/Assets")
file(WRITE "${assets}/Game.purr" "scene Main { }\n")
file(WRITE "${assets}/Partner.cs" "public class Partner : SimulatedIdentity { public Partner other; }\n")
file(WRITE "${assets}/Partner.cs.meta" "fileFormatVersion: 2\nguid: b0de0000000000000000000000000003\n")
file(WRITE "${WORK}/project/Library/Purr/csharp/Partners.purr" "component Partner { Entity<Partner> other; }\n")
file(WRITE "${WORK}/project/Library/Purr/csharp/Partners.identities.json" [=[
{"version":1,"assembly":"Partners","identities":[{"name":"Partner","class":"Partner","file":"Assets/Partner.cs",
"line":1,"fields":[{"name":"other","key":"other","kind":"state","serialized":true,"lowered":true,"shape":0}],
"requires":[],"methods":[],"commands":[]}],"shapes":[{"form":"entity","type":"Entity","of":"Partner"}],"enums":[]}
]=])
file(WRITE "${assets}/Duet.unity.meta" "fileFormatVersion: 2\nguid: b0de0000000000000000000000000100\n")
file(WRITE "${assets}/Duet.unity" [=[
%YAML 1.1
%TAG !u! tag:unity3d.com,2011:
--- !u!1 &100
GameObject:
  m_Component:
  - component: {fileID: 101}
  - component: {fileID: 102}
  m_Name: Lead
  m_IsActive: 1
--- !u!4 &101
Transform:
  m_GameObject: {fileID: 100}
  m_Children: []
  m_Father: {fileID: 0}
--- !u!114 &102
MonoBehaviour:
  m_GameObject: {fileID: 100}
  m_Enabled: 1
  m_Script: {fileID: 11500000, guid: b0de0000000000000000000000000003, type: 3}
  other: {fileID: 502}
--- !u!1001 &400
PrefabInstance:
  m_Modification:
    m_TransformParent: {fileID: 0}
    m_Modifications: []
    m_AddedComponents:
    - targetCorrespondingSourceObject: {fileID: 919132149155446097, guid: a41e0000000000000000000000000002, type: 3}
      insertIndex: -1
      addedObject: {fileID: 502}
  m_SourcePrefab: {fileID: 100100000, guid: a41e0000000000000000000000000002, type: 3}
--- !u!1 &501 stripped
GameObject:
  m_CorrespondingSourceObject: {fileID: 919132149155446097, guid: a41e0000000000000000000000000002, type: 3}
  m_PrefabInstance: {fileID: 400}
--- !u!114 &502
MonoBehaviour:
  m_GameObject: {fileID: 501}
  m_Enabled: 1
  m_Script: {fileID: 11500000, guid: b0de0000000000000000000000000003, type: 3}
]=])
execute_process(COMMAND "${PURR}" unity Assets -o Library/Purr --assets Assets --dev
    WORKING_DIRECTORY "${WORK}/project" RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(code EQUAL 0 OR NOT "${out}${err}" MATCHES "Partner[.]other")
    message(FATAL_ERROR "expected the unresolved reference to the model instance:\n${out}${err}")
endif()
file(READ "${wanted}" list)
if(NOT list MATCHES "a41e0000000000000000000000000002 0 model")
    message(FATAL_ERROR "the failed bake must request the referenced model:\n${list}\n${out}${err}")
endif()

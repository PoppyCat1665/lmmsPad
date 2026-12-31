INCLUDE(BuildPlugin)

IF(LMMS_BUILD_EMSCRIPTEN)
	BUILD_PLUGIN(delay DelayEffect.cpp DelayControls.cpp DelayControlsDialog.cpp Lfo.cpp StereoDelay.cpp MOCFILES DelayControls.h DelayControlsDialog.h EMBEDDED_RESOURCES artwork.png)
	target_link_libraries(delay eq)
ELSE()
	BUILD_PLUGIN(delay DelayEffect.cpp DelayControls.cpp DelayControlsDialog.cpp Lfo.cpp StereoDelay.cpp MOCFILES DelayControls.h DelayControlsDialog.h ../Eq/EqFader.h EMBEDDED_RESOURCES artwork.png)
ENDIF()

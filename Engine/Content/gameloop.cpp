#include "gameloop.hpp"
#include "SceneEditor/SceneEditor.hpp"

void gameloop::OnStart() {
}

void gameloop::OnUpdate(float) {
    if(!scene->playing || !Pressed(EKeys::SpaceBar))return;
    int ball=scene->Find("JumpBall");
    if(ball>=0 && scene->components[ball].body.grounded)
        scene->Impulse(ball,{0,6,0});
}

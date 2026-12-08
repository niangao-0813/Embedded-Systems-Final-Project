#include "board.h"
#include "pet_app.h"
#include "pet_ui.h"

int main(void)
{
    InputEvent event;
    PetMode previous_mode = PET_HOME;

    Board_Init();
    PetUI_Init();
    Board_FlushInputs();
    PetApp_Init(Board_NowMs());

    for (;;) {
        const PetView *view;
        uint32_t now;
        while (Board_PopInput(&event)) {
            PetApp_Handle(event);
        }
        now = Board_NowMs();
        PetApp_Update(now, Board_KeysReleased());
        Board_UpdateServo(now);
        view = PetApp_View();
        PetUI_Render(view);
        if (view->mode != previous_mode) {
            if (view->mode == PET_CATCH_RESULT && view->catch_score == CATCH_GOAL) {
                Board_CelebrateWin("CATCH");
            } else if (view->mode == PET_RESULT && view->valid_count == GAME_ROUNDS) {
                Board_CelebrateWin("PLAY");
            } else if (view->mode == PET_SNAKE_RESULT && view->snake_score == SNAKE_GOAL) {
                Board_CelebrateWin("SNAKE");
            }
            previous_mode = view->mode;
        }
    }
}

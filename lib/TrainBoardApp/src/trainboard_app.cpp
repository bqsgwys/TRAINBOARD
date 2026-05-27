#include "trainboard_app.h"
#include "trainboard_context.h"

void trainboardSetup()
{
    TrainBoardAppInternal::trainboardSetupImpl();
}

void trainboardLoop()
{
    TrainBoardAppInternal::trainboardLoopImpl();
}

#include "application.h"

#include <SDL3/SDL_main.h>

int main(int, char**)
{
    viametric::Application application;
    return application.Run();
}

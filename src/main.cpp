#include "ltsweet.h"

int main()
{
    LTSweet app;

    if (!app.init())
    {
        return 1;
    }

    app.run();

    return 0;
}
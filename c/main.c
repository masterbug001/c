#include <stdio.h>
#include <stdlib.h>
#include <time.h>

int main()
{
    srand(time(NULL));

    int numero_aleatorio = rand() % 100 + 1;
    printf("Random number between 1 and 100: %d\n", numero_aleatorio);

    printf("5 random numbers:\n");
    for (int i = 0; i < 5; i++)
    {
        printf("%d ", rand() % 100);
    }
    printf("\n\n");

    printf("Numbers between 1 and 50:\n");
    for (int i = 0; i < 10; i++)
        printf("%d ", rand() % 50 + 1);
    printf("\n");

    int dado = rand() % 6 + 1;
    printf("Dice result: %d\n", dado);

    printf("Coin: %s\n", (rand() % 2 == 0) ? "Heads" : "Tails");

    return 0;
}

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

int main()
{
    srand(time(NULL));

    int numero_aleatorio = rand() % 100 + 1;
    printf("Número aleatório entre 1 e 100: %d\n", numero_aleatorio);

    printf("5 números aleatórios:\n");
    for (int i = 0; i < 5; i++)
    {
        printf("%d ", rand() % 100);
    }
    printf("\n");

    return 0;
}

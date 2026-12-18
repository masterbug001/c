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
    printf("\n\n");

    printf("Números entre 1 e 50:\n");
    for (int i = 0; i < 10; i++)
        printf("%d ", rand() % 50 + 1);
    printf("\n");

    int dado = rand() % 6 + 1;
    printf("Resultado do dado: %d\n", dado);

    printf("Moeda: %s\n", (rand() % 2 == 0) ? "Cara" : "Coroa");

    return 0;
}

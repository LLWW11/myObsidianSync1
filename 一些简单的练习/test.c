#include <stdlib.h>
#include <stdio.h>
#include "list1.h"

int main(int argc, char const *argv[])
{
    /* code */
    node *listTest = createList();
    listTest = insertHead(listTest, 1);
    listTest = insertHead(listTest, 2);
    listTest = insertHead(listTest, 5);
    listTest = insertHead(listTest, 8);
    listTest = insertPos(listTest, 3, 66);
    traverseList(listTest);

    listTest = deleteByPosition(listTest, 2);
    traverseList(listTest);
    return 0;
}

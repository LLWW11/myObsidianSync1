/**
 * 给定两个字符串 s 和 t ，编写一个函数来判断 t 是否是 s 的 字母异位词。
示例 1:
输入: s = "anagram", t = "nagaram"
输出: true

示例 2:
输入: s = "rat", t = "car"
输出: false
 */

#include <stdio.h>
#include <stdbool.h>
#include <string.h>
bool isAnagram(char *s, char *t)
{
    int hashTable1[26] = {0};
    // 26个英文字母记录对应的出现的次数
    if (strlen(s) != strlen(t))
        return false;
    for (int i = 0; i < strlen(s); i++)
        hashTable1[s[i] - 'a']++; // 例如s[i]=a,你们hashTable[0]++,即a出现的频次++；
    for (int i = 0; i < strlen(t); i++)
        hashTable1[t[i] - 'a']--; // 再遍历另一个数组，碰到了就--；最后看是不是全0
    for (int i = 0; i < 26; i++)
    {
        if (hashTable1[i] != 0)
            return false;
    }
    return true;
}

int main(int argc, char const *argv[])
{
    char s[] = "anagram";
    char t[] = "nagaram";
    isAnagram(s, t) ? printf("true\n") : printf("false\n");
    return 0;
}

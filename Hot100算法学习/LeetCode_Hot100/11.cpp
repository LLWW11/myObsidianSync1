/**
 * 给定一个长度为 n 的整数数组 height 。
 * 有 n 条垂线，第 i 条线的两个端点是 (i, 0) 和 (i, height[i]) 。

找出其中的两条线，使得它们与 x 轴共同构成的容器可以容纳最多的水。

返回容器可以储存的最大水量。

说明：你不能倾斜容器。

输入：[1,8,6,2,5,4,8,3,7]
输出：49
解释：在此情况下，容器能够容纳水的最大值为min(8,7)*(8-7)= 49。
 */
#include <iostream>
#include <vector>
using namespace std;
class Solution
{
public:
    static int maxArea(vector<int> &height)
    {
        int area = 0;
        int r = height.size() - 1;
        int l = 0;
        while (l < r)
        {
            area = (area > (r - l) * min(height[r], height[l])) ? area : (r - l) * min(height[r], height[l]);
            if (height[l] < height[r])
                l++;
            else
                r--;
        }
        return area;
    }
};

int main(int argc, char const *argv[])
{
    vector<int> height = {1, 8, 6, 2, 5, 4, 8, 3, 7};
    cout << Solution::maxArea(height) << endl;
    return 0;
}

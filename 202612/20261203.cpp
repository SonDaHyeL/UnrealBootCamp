


//*********알고리즘*********
// (4) 하노이 탑

#include <string>
#include <vector>

using namespace std;

vector<vector<int>> answer;

void hanoi(int n, int from, int mid, int to) {
	if (n == 1) {
		answer.push_back({ from, to });
		return;
	}

	// 1. n-1개의 원판을 보조 기둥으로 이동
	hanoi(n - 1, from, to, mid);

	// 2. 가장 큰 원판을 목적지로 이동
	answer.push_back({ from, to });

	// 3. n-1개의 원판을 목적지로 이동
	hanoi(n - 1, mid, from, to);
}

vector<vector<int>> solution(int n) {
	answer.clear();
	hanoi(n, 1, 2, 3);
	return answer;
}

/*#include <string>
#include <vector>
#include <iostream>
using namespace std;

void move(int from, int to) {
	cout << from << "에서 " << to << "로 이동" << endl;
	return;
}

void hanoi(int n, int from, int mid, int to) {
	if (n == 0) return;
	hanoi(n - 1, from, to, mid);
	move(from, to);
	hanoi(n - 1, mid, from, to);
}

int main() {
	int n = 5;
	
	hanoi(n, 1, 2, 3);
	
}*/





/*
//(3)시저 암호
#include <string>
#include <vector>

using namespace std;

string solution(string s, int n) {
	string answer = "";

	for (int i = 0; i < s.size(); i++) {
		if (s[i] == ' ') {
			answer += ' ';
		}
		else if (s[i] >= 'A' && s[i] <= 'Z') {
			if (s[i] + n > 'Z') answer += s[i] + n - 26;
			else answer += s[i] + n;
		}
		else if (s[i] >= 'a' && s[i] <= 'z') {
			if (s[i] + n > 'z') answer += s[i] + n - 26;
			else     answer += s[i] + n;
		}
		else answer += s[i] + n;
	}

	return answer;
}*/


/*

//*********알고리즘*********
//(2)삼각 달팽이 문제

#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>

int* solution(int n) {
	// return 값은 malloc 등 동적 할당을 사용해주세요. 할당 길이는 상황에 맞게 변경해주세요.
	int* answer = (int*)calloc(n * (n + 1) / 2, sizeof(int));
	int num = 1;

	// 달팽이 모양을 그릴 임시 2차원 배열 동적 할당 (n x n)
	int** arr = (int**)malloc(sizeof(int*) * n);
	for (int i = 0; i < n; i++) {
		arr[i] = (int*)calloc(n, sizeof(int));
	}



	int top = 0;
	int left = 0;
	int bottom = n - 1;
	int right = n - 1;
	int total = n * (n + 1) / 2;
	while(true){
		if (num > total) break;
		
		//세로 직선
		for (int j = top; j <= bottom; ++j) {
			arr[j][left] = num;
			num++;
		}
		//가로 직선
		for (int j = left +1; j <= right; ++j) {
			arr[bottom][j] = num;
			num++;
		}
		// 대각선 
		int r = bottom - 1;
		int c = right - 1;
		while (r > top && num <= total) {
			arr[r--][c--] = num++;
		}

	
		left++;
		top +=2;
		right -= 2;
		bottom--;
		
	}
	
	//정답 입력
	int idx = 0;
	for (int i = 0; i < n; i++) {
		for (int j = 0; j < n; j++) {
			if (arr[i][j] != 0) {
				answer[idx++] = arr[i][j];
			}
		}
	}
	
	for (int i = 0; i < n; i++) {
		free(arr[i]);
	}
	free(arr);
	
	
	return answer;


}*/


/*
if n = 4? 4*2+2
1   
2 9   
3 10 8 
4 5  6  7 

1 2 9 3 10 8 4 5 6 7

n = 4 -> 10  4*2+2
n = 5 -> 15  5*3
n = 6 -> 21  6*3+3
n = 7 -> 28  7*4
n = 8 -> 36  8*5 64 32 +4
n = 9 -> 45  9*5 40 + 5
n = 10 -> 55 10*5+5
n = 11 -> 63 11*5+8

36=6
18 +3
1
2 15
3 16 14
4 17 21 13
5 18 19 20 12
6 7  8  9  10 11

49 
25 + 3
n = 7 -> 28
1              
2  22 21 20 19 18
3  23          17
4  24          16
5  25          15
6  26 27 28    14
7 8 9 10 11 12 13

*/










//(1)행렬의 곱 계산하기
/*#include <string>
#include <vector>
using namespace std;
vector<vector<int>> solution(vector<vector<int>> arr1, vector<vector<int>> arr2) {
	vector<vector<int>> answer(arr1.size(), vector<int>(arr2[0].size(), 0));

	for (int i = 0; i < arr1.size(); ++i) {
		for (int j = 0; j < arr2[0].size(); ++j) {
			for (int k = 0; k < arr1[i].size();++k) {

				answer[i][j] += arr1[i][k] * arr2[k][j];
			}
		}
	}
	return answer;
}*/

/*

2  3  2   |   5  4  3
4  2  4   |   2  4  1
3  1  4   |   3  1  1

   00   00   01   10    02  20      00   01   01   11   02   12      00   02   01   12   02   22      
00 (2 * 5) + (3 * 2) + (2 * 3) | 01 (2 * 4) + (3 * 4) + (2 * 1) | 02 (2 * 3) + (3 * 1) + (2 * 1)

10   00   11   10   12   20   
(4 * 5) + (2 * 2) + (4 * 3) | (4 * 4) + (2 * 4) + (4 * 1) | (4 * 3) + (2 * 1) + (4 * 1) 
(3 * 5) + (1 * 2) + (4 * 3) | (3 * 4) + (1 * 4) + (4 * 1) | (3 * 3) + (1 * 1) + (4 * 1)

*/
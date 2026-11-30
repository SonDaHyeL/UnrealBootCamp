

#include <iostream>
using namespace std;
const int MAX_EXP_COUNT = 100;

class ExpStack {
	int count = 0;
	float data[MAX_EXP_COUNT] = { 0 };
public:
	bool push(float exp) { //경험치 넣기
		if (count >= MAX_EXP_COUNT) {
			cout << "Stack is Full!" << endl;
			return false;
		}

		data[count] = exp;
		count++;
		return true;
	}

	float pop() { //경험치 빼기
		count--;
		cout << data[count] << endl;
		return data[count];
	}
};

void main() {
	ExpStack stack;
	stack.push(1.1f);
	stack.push(2.2f);
	stack.push(3.3f);

	stack.pop();
	stack.pop();
	stack.pop();
}




/*
#include <iostream>
#include <cstring>
using namespace std;

template <typename T1, typename T2> //함수 템플릿 정의
void ShowData(T1 a, T2 b) {
	cout << a << " ";
	cout << b << endl;
}



template <typename T> //함수 템플릿 정의
int SizeOf(T a) {
	return sizeof(a);
}
template<> //특수화 : 템플릿에서 특정 자료형의 기능을 새로 정의하는 것
int SizeOf(const char* a) {
	return strlen(a);
}



int main() {
	ShowData(1, 2);
	ShowData(3, 2.5);

	int i = 10;
	double e = 7.7;
	const char* str = "Good Morning!";

	cout << SizeOf(i) << endl;
	cout << SizeOf(e) << endl;
	cout << SizeOf(str) << endl;

	return 0;
}*/




/*#include <iostream>
using namespace std;

class Point {
private:
	int x, y;
public:
	Point(int _x, int _y) : x(_x), y(_y) {}
	void ShowPosiotion();
	friend Point operator+(const Point&, const Point&);

	Point operator+(const Point& p);
	Point operator+(const int p);

	Point& operator++();
	friend Point& operator--(Point& p);
};

void Point::ShowPosiotion() {
	cout << x << " " << y << endl;
}

Point operator+(const Point& p1, const Point& p2) {
	Point temp(p1.x + p2.x, p1.y + p2.y);
	return temp;
}

Point Point::operator+(const Point& p) {
	Point temp(x + p.x, x + p.y);
	return temp;
}

Point Point::operator+(const int p) {
	Point temp(x + p, y + p);
	return temp;
}

Point& Point::operator++() { //멤버 함수
	x++;
	y++;
	return *this;
}

Point& operator--(Point& p) { //전역 함수
	p.x--;
	p.y--;
	return p;
}




int main(){
	Point p1(1,2);
	Point p2(3,1);
	Point p3 = p1 + p2;
	p3.ShowPosiotion();

	Point p(1, 2);
	++p;
	p.ShowPosiotion(); //2,3
	--p;
	p.ShowPosiotion(); //1,2
	++(++p);
	p.ShowPosiotion(); //3,4
	--(--p);
	p.ShowPosiotion(); //1,2
	return 0;

	//*** 선연산과 후연산은 (int)로 구분함.
	//++p -> p.operator++();
	//p++ -> p.operator++(int);
	//--p -> p.operator--();
	//p-- -> p.operator--(int);
}*/




/*namespace mystd {
	const char* endl = "\n";
	class ostream // class ostream 정의
	{
	public:
		ostream& operator<<(const char* str) {
			printf("%s", str);
			return *this;
		}
		ostream& operator<<(int i) {
			printf("%d", i);
			return *this;
		}
		ostream& operator<<(double i) {
			printf("%e", i);
			return *this;
		}
	};
	ostream cout; //ostream 객체 생성
}

class Person {
private:
	char* name;
public: 
	Person(char* _name);
	Person(const Person& p);
	~Person();
	friend ostream& operator
};*/



/*#include <stdio.h>
namespace mystd {
	const char* endl = "\n";
	class ostream // class ostream 정의
	{
	public:
		ostream& operator<<(const char* str) {
			printf("%s", str);
			return *this;
		}
		ostream& operator<<(int i) {
			printf("%d", i);
			return *this;
		}
		ostream& operator<<(double i) {
			printf("%e", i);
			return *this;
		}
	};
	ostream cout; //ostream 객체 생성
} //mystd 이름공간 끝
	  
using mystd::cout;
using mystd::endl;

int main() {
	cout << "Hello World" << endl << 3.14 << endl;
	return 0;
}

*/

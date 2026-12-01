
#include <iostream>
#include <vector>
#include <string>
#include <limits>
#include <windows.h>
using namespace std;

// 학생 한 명의 정보를 관리하는 클래스
class Student {
    string name;
    int kor, eng, math, total;
    double avg;

public:
    Student() {
        init();
    }

    void init() {
        name = "";
        kor = 0;
        eng = 0;
        math = 0;
        total = 0;
        avg = 0;
    }

    void set(string name, int kor, int eng, int math) {
        this->name = name;
        this->kor = kor;
        this->eng = eng;
        this->math = math;

        SetTotal();
        SetAvg();
    }

    string GetName() const { return name; }
    int GetKor() const { return kor; }
    int GetEng() const { return eng; }
    int GetMath() const { return math; }
    int GetTotal() const { return total; }
    double GetAvg() const { return avg; }

    void SetTotal() {
        total = kor + eng + math;
    }

    void SetAvg() {
        avg = total / 3.0;
    }
};


// 학생 정보 출력 함수
void ShowStudent(const Student& s, int index) {
    cout << "학생 번호 : " << index << endl;
    cout << "이름 : " << s.GetName() << endl;
    cout << "국어 : " << s.GetKor() << endl;
    cout << "영어 : " << s.GetEng() << endl;
    cout << "수학 : " << s.GetMath() << endl;
    cout << "총점 : " << s.GetTotal() << endl;
    cout << "평균 : " << s.GetAvg() << endl;
    cout << "------------------------------------------" << endl;
}


// 학생 목록 조회
void ShowList(const vector<Student>& list) {
    system("cls");

    cout << "------------------------------------------" << endl;
    cout << "              학생 목록 조회" << endl;
    cout << "------------------------------------------" << endl;

    if (list.empty()) {
        cout << "등록된 학생이 없습니다." << endl;
    }
    else {
        vector<Student>::const_iterator it = list.begin();

        int index = 1;

        for (; it != list.end(); ++it) {
            ShowStudent(*it, index);
            index++;
        }
    }

    system("pause");
}


// 학생 추가
void AddStudent(vector<Student>& list) {
    system("cls");

    cout << "------------------------------------------" << endl;
    cout << "               학생 추가" << endl;
    cout << "------------------------------------------" << endl;

    string name;
    int kor, eng, math;

    cout << "이름 : ";
    cin >> name;

    cout << "국어 : ";
    cin >> kor;

    cout << "영어 : ";
    cin >> eng;

    cout << "수학 : ";
    cin >> math;

    if (cin.fail() || kor < 0 || kor > 100 ||
        eng < 0 || eng > 100 ||
        math < 0 || math > 100) {

        cout << "잘못된 입력입니다. 점수는 0~100 사이여야 합니다." << endl;

        cin.clear();
        
        system("pause");
        return;
    }

    Student s;
    s.set(name, kor, eng, math);

    list.push_back(s);

    cout << "\n학생이 추가되었습니다!" << endl;

    system("pause");
}


// 학생 삭제
void DeleteStudent(vector<Student>& list) {
    system("cls");

    cout << "------------------------------------------" << endl;
    cout << "               학생 삭제" << endl;
    cout << "------------------------------------------" << endl;

    if (list.empty()) {
        cout << "삭제할 학생이 없습니다." << endl;
        system("pause");
        return;
    }

ShowListWithoutPause:
    int index = 1;

    for (vector<Student>::const_iterator it = list.begin();
        it != list.end(); ++it) {

        cout << index << ". " << it->GetName() << endl;
        index++;
    }

    cout << "\n삭제할 학생 번호를 입력하세요 : ";

    int num;
    cin >> num;

    if (cin.fail() || num < 1 || num >(int)list.size()) {
        cout << "잘못된 번호입니다." << endl;

        cin.clear();
       
        system("pause");
        return;
    }

    list.erase(list.begin() + num - 1);

    cout << "학생이 삭제되었습니다!" << endl;

    system("pause");
}


// 학생 검색
void SearchStudent(const vector<Student>& list) {
    system("cls");

    cout << "------------------------------------------" << endl;
    cout << "               학생 검색" << endl;
    cout << "------------------------------------------" << endl;

    string name;

    cout << "검색할 학생 이름 : ";
    cin >> name;

    bool found = false;
    int index = 1;

    for (vector<Student>::const_iterator it = list.begin();
        it != list.end(); ++it) {

        if (it->GetName() == name) {
            ShowStudent(*it, index);
            found = true;
        }

        index++;
    }

    if (!found) {
        cout << "해당 학생을 찾을 수 없습니다." << endl;
    }

    system("pause");
}


// 메인 함수
int main() {
    vector<Student> StudentList;
    StudentList.reserve(10);

    while (true) {
        system("cls");

        cout << "------------------------------------------" << endl;
        cout << "             학생 관리 프로그램" << endl;
        cout << "------------------------------------------" << endl << endl;

        cout << " 1. 학생 목록 조회" << endl;
        cout << " 2. 학생 추가" << endl;
        cout << " 3. 학생 삭제" << endl;
        cout << " 4. 학생 검색" << endl;
        cout << " 5. 프로그램 종료" << endl << endl;

        cout << "> 할 작업을 고르시오 : ";

        int input;
        cin >> input;

        if (cin.fail()) {
            cin.clear();
           
            continue;
        }

        switch (input) {
        case 1:
            ShowList(StudentList);
            break;

        case 2:
            AddStudent(StudentList);
            break;

        case 3:
            DeleteStudent(StudentList);
            break;

        case 4:
            SearchStudent(StudentList);
            break;

        case 5:
            cout << "프로그램을 종료합니다." << endl;
            return 0;

        default:
            cout << "잘못된 메뉴입니다." << endl;
            system("pause");
            break;
        }
    }
}





/*
//List를 이용해서 스택 만들기

template<typename T>
class Stack {
	list<T> data;
	bool LIFO; // true면 후입선출, 아니면 선입선출
public:

	Stack() {
		LIFO = true;
		data.clear();
	}

	void SetLIFO(bool lifo) {
		LIFO = lifo;
	}

	void clear() {
		if(false == data.empty())
		data.clear();
	}

	int count() {
		return data.size();
	}

	void push_LS(T a) {
		data.push_back(a);
	}

	T pop_LS(T* _data) {
		if (data.empty()) {
			cout << "Stack is Empty!" << endl;
			return T();
		}

		T value;

		if (LIFO) {
			value = data.back();
			*_data = value;
			data.pop_back();
		}
		else {
			value = data.front();
			*_data = value;
			data.pop_front();
		}

		return value;
	}
};


int main() {
	Stack<int> stack;
	cout << "Start Count : " << stack.count() << endl;
	stack.push_LS(1);
	stack.push_LS(2);
	stack.push_LS(3);
	cout << "Push Count : " << stack.count() << endl;

	int a = 0;
	//stack.SetLIFO(false);

	cout << stack.pop_LS(&a) << endl;
	cout << stack.pop_LS(&a) << endl;
	cout << stack.pop_LS(&a) << endl;

	return 0;
}*/




/*void main() {
	list<int> li;
	li.push_back(8);
	li.push_back(9);
	li.push_front(3);
	li.push_front(1);
	li.push_front(7);
	li.push_front(5);
	
	li.sort(); //정렬, 지본적으로 올림차순 내부에 함수를 넣는 것도 가능!

	list<int>::iterator it = li.begin();
	li.insert(it, 10); //it 자리에 10을 추가로 삽입. 맨 첫 자리니까 제일 먼저.
	li.insert(it, 3, 30); //it 자리에 30을 3개 추가로 삽입.
	for (it = li.begin(); it != li.end(); it++) {
		cout << *it << endl;
	}
}*/






/*class Printer
{
	int a = 0;
public:
	void print()
	{
		++a;
		cout << "안녕" << a << endl;;
	}
};

template <typename T>
class MySingleton
{
	static T* _Singleton;
public:
	static T* GetSingleton()
	{
		if (NULL == _Singleton)
		{
			_Singleton = new T;
		}
		return (_Singleton);
	}

	static void Release()
	{
		delete _Singleton;
		_Singleton = NULL;
	}


};

template <typename T>
T* MySingleton<T>::_Singleton = nullptr;


Printer p1;
int main()
{
	Printer* p1 = MySingleton<Printer>::GetSingleton();
	MySingleton<Printer>::Release();
	Printer* p2 = MySingleton<Printer>::GetSingleton();

	MySingleton<Printer>::GetSingleton()->print();
	MySingleton<Printer>::GetSingleton()->print();
	return 0;
}*/
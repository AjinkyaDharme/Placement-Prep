class DLL{
    public:
        struct Node{
          int val;
          Node* nxt;
          Node* prev;  
          
          Node(int x):val{x},nxt{nullptr},prev{nullptr}{}
        };
        
        Node* head;
        Node* tail;
        
        DLL(): head{nullptr},tail{nullptr}{}
        
        ~DLL(){
            Node* n=head;
            while(n){
                Node* temp=n;
                n=n->nxt;
                delete temp;
            }
        }
        
        void push_front(int val){
            Node* n1=new Node(val);
            if(head==nullptr){
                head=tail=n1;
            }
            else{
                n1->nxt=head;
                head->prev=n1;
                head=n1;
            }
        }
        
        void push_back(int val){
            Node* n1=new Node(val);
            if(head==nullptr){
                head=tail=n1;
            }
            else{
                tail->nxt=n1;
                n1->prev=tail;
                tail=n1;
            }
        }
        
        Node search(int x){
            Node* n=head;
            while(n){
                if(n->val==x) return 1;
                n=n->nxt;
            }
            return 0;
        }
        
        void erase(int x){
            Node* n=head;
            while(n && n->val!=x){
                n=n->nxt;
            }
            
            if(!n) return;
            
            if(n->prev){
                n->prev->nxt=n->nxt;
            }
            else{
                head=n->nxt;
            }
            
            if(n->nxt){
                n->nxt->prev=n->prev;
            }
            else{
                tail=n->prev;
            }
            
            delete n;
        }       
};











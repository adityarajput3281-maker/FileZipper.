#ifndef HUFFMAN_H
#define HUFFMAN_H

#include <iostream>
#include <fstream>
#include <map>
#include <queue>
#include <string>
#include <vector>
#include <algorithm>
using namespace std;

struct Node{
    char ch;
    int freq;
    unsigned char minc;
    Node *left,*right;

    Node(char c,int f):ch(c),freq(f),minc((unsigned char)c),left(0),right(0){}

    Node(Node *a,Node *b){
        ch='\0';
        freq=a->freq+b->freq;
        minc=min(a->minc,b->minc);
        left=a;
        right=b;
    }
};

struct Compare{
    bool operator()(Node *a,Node *b){
        if(a->freq!=b->freq)
            return a->freq>b->freq;
        return a->minc>b->minc;
    }
};

inline Node* buildTree(map<char,int>& freq){
    priority_queue<Node*,vector<Node*>,Compare> pq;

    for(auto x:freq)
        pq.push(new Node(x.first,x.second));

    if(pq.empty())
        return NULL;

    while(pq.size()>1){
        Node *a=pq.top();
        pq.pop();
        Node *b=pq.top();
        pq.pop();
        pq.push(new Node(a,b));
    }
    return pq.top();
}

inline void makeCodes(Node *root,string code,map<char,string>& codes){
    if(!root)
        return;

    if(!root->left&&!root->right){
        codes[root->ch]=code.empty()?"0":code;
        return;
    }

    makeCodes(root->left,code+"0",codes);
    makeCodes(root->right,code+"1",codes);
}

inline void deleteTree(Node *root){
    if(!root)
        return;
    deleteTree(root->left);
    deleteTree(root->right);
    delete root;
}

inline bool compressFile(string inputPath,string outputPath,string& errorMessage){
    ifstream in(inputPath.c_str(),ios::binary);
    if(!in){
        errorMessage="Cannot open the selected file.";
        return false;
    }

    string text((istreambuf_iterator<char>(in)),istreambuf_iterator<char>());
    in.close();

    if(text.empty()){
        errorMessage="The selected file is empty.";
        return false;
    }

    map<char,int> freq;
    for(char c:text)
        freq[c]++;

    Node *root=buildTree(freq);
    map<char,string> codes;
    makeCodes(root,"",codes);

    ofstream out(outputPath.c_str(),ios::binary);
    if(!out){
        deleteTree(root);
        errorMessage="Cannot create the output file.";
        return false;
    }

    int n=(int)freq.size();
    out.write((char*)&n,sizeof(n));

    for(auto x:freq){
        out.write(&x.first,1);
        out.write((char*)&x.second,sizeof(x.second));
    }

    unsigned char buffer=0;
    int bits=0;

    for(char c:text){
        for(char b:codes[c]){
            buffer=(buffer<<1)|(b-'0');
            bits++;

            if(bits==8){
                out.write((char*)&buffer,1);
                buffer=0;
                bits=0;
            }
        }
    }

    int padding=0;
    if(bits>0){
        padding=8-bits;
        buffer<<=padding;
        out.write((char*)&buffer,1);
    }

    unsigned char pad=(unsigned char)padding;
    out.write((char*)&pad,1);

    bool success=out.good();
    out.close();
    deleteTree(root);

    if(!success){
        errorMessage="Error writing the compressed file.";
        return false;
    }

    return true;
}

inline bool decompressFile(string inputPath,string outputPath,string& errorMessage){
    ifstream in(inputPath.c_str(),ios::binary);
    if(!in){
        errorMessage="Cannot open the compressed file.";
        return false;
    }

    in.seekg(0,ios::end);
    streamoff fileSize=in.tellg();

    if(fileSize<(streamoff)(sizeof(int)+1)){
        in.close();
        errorMessage="Invalid or incomplete compressed file.";
        return false;
    }

    in.seekg(0,ios::beg);
    int n=0;
    in.read((char*)&n,sizeof(n));

    if(!in||n<1||n>256){
        in.close();
        errorMessage="Invalid frequency table.";
        return false;
    }

    streamoff dataStart=sizeof(int)+(streamoff)n*(sizeof(char)+sizeof(int));

    if(fileSize<dataStart+1){
        in.close();
        errorMessage="Incomplete frequency table.";
        return false;
    }

    map<char,int> freq;
    long long totalCharacters=0;

    for(int i=0;i<n;i++){
        char c;
        int f;
        in.read(&c,1);
        in.read((char*)&f,sizeof(f));

        if(!in||f<=0||freq.count(c)){
            in.close();
            errorMessage="Invalid frequency data.";
            return false;
        }

        freq[c]=f;
        totalCharacters+=f;
    }

    Node *root=buildTree(freq);
    if(!root){
        in.close();
        errorMessage="Cannot rebuild the Huffman tree.";
        return false;
    }

    in.seekg(0,ios::end);
    fileSize=in.tellg();

    streamoff dataEnd=fileSize-1;
    streamoff dataBytes=dataEnd-dataStart;

    in.seekg(-1,ios::end);
    unsigned char padding=0;
    in.read((char*)&padding,1);

    if(!in||padding>7||dataBytes<0||(dataBytes==0&&padding!=0)){
        deleteTree(root);
        in.close();
        errorMessage="Invalid compressed data.";
        return false;
    }

    if(dataBytes>0){
        in.clear();
        in.seekg(dataEnd-1,ios::beg);
        unsigned char lastByte=0;
        in.read((char*)&lastByte,1);

        if(!in||(padding>0&&(lastByte&((1<<padding)-1))!=0)){
            deleteTree(root);
            in.close();
            errorMessage="Invalid padding bits.";
            return false;
        }
    }

    in.clear();
    in.seekg(dataStart,ios::beg);

    ofstream out(outputPath.c_str(),ios::binary);
    if(!out){
        deleteTree(root);
        in.close();
        errorMessage="Cannot create the restored file.";
        return false;
    }

    long long decoded=0;

    if(!root->left&&!root->right){
        if(totalCharacters>0&&dataBytes==0){
            out.close();
            in.close();
            deleteTree(root);
            errorMessage="Missing compressed data.";
            return false;
        }

        for(long long i=0;i<root->freq;i++)
            out.put(root->ch);

        decoded=root->freq;
    }
    else{
        Node *current=root;

        for(streamoff j=0;j<dataBytes;j++){
            unsigned char byte=0;
            in.read((char*)&byte,1);

            if(!in){
                out.close();
                in.close();
                deleteTree(root);
                errorMessage="Error reading compressed data.";
                return false;
            }

            int limit=8;
            if(j==dataBytes-1)
                limit=8-padding;

            for(int i=7;i>=8-limit;i--){
                int bit=(byte>>i)&1;

                current=(bit==0)?current->left:current->right;

                if(!current){
                    out.close();
                    in.close();
                    deleteTree(root);
                    errorMessage="Invalid Huffman data.";
                    return false;
                }

                if(!current->left&&!current->right){
                    out.put(current->ch);
                    decoded++;
                    current=root;

                    if(decoded>totalCharacters){
                        out.close();
                        in.close();
                        deleteTree(root);
                        errorMessage="Decoded data exceeds the expected size.";
                        return false;
                    }
                }
            }
        }

        if(current!=root||decoded!=totalCharacters){
            out.close();
            in.close();
            deleteTree(root);
            errorMessage="Incomplete or invalid compressed data.";
            return false;
        }
    }

    bool success=out.good();
    out.close();
    in.close();
    deleteTree(root);

    if(!success){
        errorMessage="Error writing the restored file.";
        return false;
    }

    return true;
}

#endif
// Mede (1) se a avaliacao rapida (concatenacao) bate com a completa e
// (2) o custo por avaliacao conforme o numero de vizinhos avaliados por sequencia.
// Compilar: g++ -O3 -std=c++20 -Ilib/pt-api/include scripts/bench_amortized_eval.cpp src/SMRDSDST.cpp -pthread -o build/bench_amortized_eval
// Usar:     build/bench_amortized_eval data/instances/Instances/in18_301.dat
#include "../src/SMRDSDST.h"
#include <array>
#include <chrono>
#include <random>
#include <algorithm>
#include <iostream>

using clk = std::chrono::steady_clock;
static double ms(clk::time_point a){return std::chrono::duration<double,std::milli>(clk::now()-a).count();}
int main(int argc,char**argv){
  SMRDSDST p(argv[1]);
  std::mt19937 g(1);
  solSMRDSDST s = p.constructionRandom();
  int n = s.sequence.size();
  // 1) corretude: rapida == completa em milhares de movimentos de cada tipo
  long bad=0, tot=0;
  for(int t=0;t<3000;t++){
    std::shuffle(s.sequence.begin(), s.sequence.end(), g);
    for(int k=0;k<20;k++){
      int a=g()%n,b=g()%n; if(a==b) continue;
      solSMRDSDST q=s; std::swap(q.sequence[a],q.sequence[b]);
      bad += p.evaluateSwap(s,a,b)!=p.evaluate(q); tot++;
      int f=std::min(a,b), l=std::max(a,b);
      q=s; std::reverse(q.sequence.begin()+f,q.sequence.begin()+l+1);
      bad += p.evaluateInversion(s,f,l)!=p.evaluate(q); tot++;
      int bs=g()%n, bl=1+g()%(n-bs), ip=g()%(n-bl+1);
      q=s; std::vector<int> blk(q.sequence.begin()+bs,q.sequence.begin()+bs+bl);
      q.sequence.erase(q.sequence.begin()+bs,q.sequence.begin()+bs+bl);
      q.sequence.insert(q.sequence.begin()+ip,blk.begin(),blk.end());
      bad += p.evaluateInsertion(s,bs,bl,ip)!=p.evaluate(q); tot++;
    }
  }
  std::cout<<"n="<<n<<" corretude: "<<tot<<" avaliacoes, divergencias="<<bad<<"\n";
  // 2) custo por numero de vizinhos avaliados da MESMA sequencia
  std::cout<<"avaliacoes_por_sequencia  rapida(us/aval)  completa(us/aval)\n";
  for(int K: {1,2,5,20,n,5*n,n*(n-1)/2}){
    int seqs = std::max(1, 200000/K/ (n>100?4:1)); if(seqs>20000) seqs=20000;
    std::vector<std::array<int,2>> mv(K); double sink=0;
    auto t0=clk::now();
    for(int i=0;i<seqs;i++){
      std::shuffle(s.sequence.begin(), s.sequence.end(), g);
      for(int k=0;k<K;k++){int a=g()%n,b=g()%n; if(a==b) b=(a+1)%n; mv[k]={a,b}; }
      for(int k=0;k<K;k++) sink+=p.evaluateSwap(s,mv[k][0],mv[k][1]);
    }
    double fast=ms(t0);
    t0=clk::now(); std::mt19937 g2(1);
    for(int i=0;i<seqs;i++){
      std::shuffle(s.sequence.begin(), s.sequence.end(), g2);
      for(int k=0;k<K;k++){int a=g2()%n,b=g2()%n; if(a==b) b=(a+1)%n;
        solSMRDSDST q=s; std::swap(q.sequence[a],q.sequence[b]); sink+=p.evaluate(q);}
    }
    double full=ms(t0);
    std::cout<<K<<"  "<<1000*fast/(double(seqs)*K)<<"  "<<1000*full/(double(seqs)*K)<<"   (sink "<<(sink>0)<<")\n";
  }
}

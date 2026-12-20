#include <wincrypt.h>
#include <bcrypt.h>
#include <span>
#include <fstream>
#include <filesystem>
#include <vector>
namespace fs=std::filesystem;
using namespace std;
using Bytes=span<unsigned char>;
const wstring ids[]={L"pibmnjjfpojnakckilflcboodkndkibb",L"amicfiagmpbgfiiopieeemlkblfeeeip"};
void requireOk(bool ok){if(!ok) throw 1;}
unsigned varint(Bytes& b){
 unsigned n=0;
 for(unsigned i=0;i<32;i+=7){
  requireOk(!b.empty()); auto v=b.front(); b=b.subspan(1);
  n|=(v&127u)<<i; if(v<128)return n;
 }
 throw 1;
}
Bytes field(Bytes b,unsigned tag,int index=0){
 while(!b.empty()){
  auto t=varint(b); requireOk((t&7)==2);
  auto n=varint(b); requireOk(n<=b.size());
  if(t/8==tag && !index--)return b.first(n);
  b=b.subspan(n);
 }
 return {};
}
vector<unsigned char> digest(initializer_list<Bytes> chunks){
 BCRYPT_ALG_HANDLE alg{}; BCRYPT_HASH_HANDLE hash{};
 requireOk(!BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0));
 auto status=BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0);
 vector<unsigned char> out(32);
 for(auto c:chunks)if(!status)status=BCryptHashData(hash,c.data(),(ULONG)c.size(),0);
 if(!status)status=BCryptFinishHash(hash,out.data(),32,0);
 if(hash)BCryptDestroyHash(hash); BCryptCloseAlgorithmProvider(alg,0);
 requireOk(!status);return out;
}
Bytes verifyPackage(Bytes file,wstring id,string& publicKey){
 requireOk(file.size()>12&&!memcmp(file.data(),"Cr24\3\0\0\0",8));
 DWORD n; memcpy(&n,file.data()+8,4);requireOk(n<file.size()-12);
 auto header=file.subspan(12,n),zip=file.subspan(12+n),data=field(header,10000);
 auto raw=field(data,1);requireOk(raw.size()==16);
 for(int j=0;j<32;j++)requireOk(id[j]==L'a'+((raw[j/2]>>(j%2?0:4))&15));
 unsigned char prefix[]="CRX3 SignedData";DWORD len=(DWORD)data.size();
 auto h=digest({prefix,Bytes((unsigned char*)&len,4),data,zip});
 for(int i=0;;i++){
  auto proof=field(header,2,i);requireOk(!proof.empty());
  auto key=field(proof,1),sig=field(proof,2);
  if(memcmp(digest({key}).data(),raw.data(),16))continue;
  CERT_PUBLIC_KEY_INFO* info{};DWORD size=0;
  requireOk(CryptDecodeObjectEx(X509_ASN_ENCODING,X509_PUBLIC_KEY_INFO,key.data(),(DWORD)key.size(),CRYPT_DECODE_ALLOC_FLAG,nullptr,&info,&size));
  BCRYPT_KEY_HANDLE pub{};
  auto ok=CryptImportPublicKeyInfoEx2(X509_ASN_ENCODING,info,0,nullptr,&pub); LocalFree(info);requireOk(ok);
  BCRYPT_PKCS1_PADDING_INFO pad{BCRYPT_SHA256_ALGORITHM};
  auto status=BCryptVerifySignature(pub,&pad,h.data(),32,sig.data(),(DWORD)sig.size(),BCRYPT_PAD_PKCS1);
  BCryptDestroyKey(pub);requireOk(!status);
  DWORD length=0;
  auto encode=[&](char* dst){return CryptBinaryToStringA(key.data(),(DWORD)key.size(),CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF,dst,&length);};
  requireOk(encode(nullptr));publicKey.resize(length);requireOk(encode(publicKey.data()));publicKey.resize(length);
  return zip;
 }
}
void runTool(wstring tool,wstring args,fs::path folder){
 wchar_t dir[MAX_PATH];GetSystemDirectory(dir,MAX_PATH);
 wstring exe=wstring(dir)+L"\\"+tool+L".exe",cmd=L"\""+exe+L"\" "+args;
 STARTUPINFO si{sizeof(si)};PROCESS_INFORMATION pi{};
 requireOk(CreateProcess(exe.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,folder.c_str(),&si,&pi));
 CloseHandle(pi.hThread);WaitForSingleObject(pi.hProcess,INFINITE);
 DWORD code=1; GetExitCodeProcess(pi.hProcess,&code); CloseHandle(pi.hProcess);requireOk(!code);
}
int prepare(fs::path folder,int i,bool offline=false){
 int stage=1;
 try{
  fs::create_directories(folder);
  if(!offline)runTool(L"curl",L"-fsSL --proto =https --retry 2 --max-time 180 --max-filesize 67108864 -o package.crx \"https://clients2.google.com/service/update2/crx?response=redirect&prodversion=145.0.0.0&acceptformat=crx3&x=id%3D"+ids[i]+L"%26uc\"",folder);
  stage=2;
  vector<unsigned char> bytes(fs::file_size(folder/"package.crx"));
  requireOk(!!ifstream(folder/"package.crx",ios::binary).read((char*)bytes.data(),bytes.size()));
  string publicKey;auto zip=verifyPackage(bytes,ids[i],publicKey);
  stage=3;
  requireOk(!!ofstream(folder/"package.zip",ios::binary).write((char*)zip.data(),zip.size()));
  fs::create_directories(folder/"extension");
  runTool(L"tar",L"-xf package.zip -C extension",folder);
  fs::remove(folder/"package.zip");fs::remove(folder/"package.crx");
  auto manifest=folder/"extension/manifest.json";
  ifstream input(manifest,ios::binary);
  string json((istreambuf_iterator<char>(input)),{});input.close();
  requireOk(json.find('{')!=string::npos);
  // Keep the store ID for unpacked extensions.
  if(json.find("\"key\"")==string::npos){
   json.insert(json.find('{')+1,"\"key\":\""+publicKey+"\",");
   requireOk(!!(ofstream(manifest,ios::binary)<<json));
  }
  return 0;
 }catch(...){return stage;}
}

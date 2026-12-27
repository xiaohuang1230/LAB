#include "BorrowService.h"
#include <sstream>
#include <fstream>
#include <cstdio>
#include <stdexcept>

using namespace lab;
using std::string;
namespace {
DataService data;
BorrowService service(data);
string directory, output;
bool dirty=false;
string quote(const string& s) {
    string out="\"";
    for(unsigned char c:s){
        if(c=='"' || c=='\\') out+='\\';
        if(c<32){char buf[7];std::snprintf(buf,sizeof(buf),"\\u%04x",unsigned(c));out+=buf;}
        else out+=char(c);
    }
    return out+'"';
}
template<class T> void check(const T& result){
    if(!result.ok()) throw std::runtime_error(result.message.empty()?"操作失败":result.message);
}
string snapshot(){
    std::ostringstream o;
    o<<"{\"dirty\":"<<dirty<<",\"projects\":[";
    string sep;
    for(auto& p:service.statistics()){
        o<<sep<<"{\"id\":"<<quote(p.projectId)<<",\"name\":"<<quote(p.projectName)
         <<",\"leader\":"<<quote(data.getProject(p.projectId).value->leaderId)
         <<",\"desc\":"<<quote(data.getProject(p.projectId).value->description)
         <<",\"stats\":["<<p.owned<<","<<p.borrowedIn<<","<<p.lentOut<<","<<p.overdueIn<<","<<p.overdueOut<<"]}";
        sep=",";
    }
    sep=""; o<<"],\"people\":[";
    for(auto& p:data.listPersons()){
        o<<sep<<"{\"id\":"<<quote(p.personId)<<",\"name\":"<<quote(p.name)<<",\"p\":"<<quote(p.projectId)
         <<",\"role\":"<<quote(p.role)<<",\"phone\":"<<quote(p.phone)<<"}";
        sep=",";
    }
    sep=""; o<<"],\"devices\":[";
    for(auto& d:data.listDevices()){
        o<<sep<<"{\"id\":"<<quote(d.deviceId)<<",\"name\":"<<quote(d.name)<<",\"p\":"<<quote(d.ownerProjectId)
         <<",\"model\":"<<quote(d.model)<<",\"state\":"<<int(d.status)<<",\"place\":"<<quote(d.location)
         <<",\"purchase\":"<<quote(d.purchaseDate)<<"}";
        sep=",";
    }
    sep=""; o<<"],\"records\":[";
    for(auto& r:service.listRecords()){
        o<<sep<<"{\"id\":"<<quote(r.recordId)<<",\"d\":"<<quote(r.deviceId)<<",\"l\":"<<quote(r.lenderProjectId)
         <<",\"p\":"<<quote(r.borrowerProjectId)<<",\"u\":"<<quote(r.borrowerPersonId)
         <<",\"start\":"<<quote(r.borrowDate)<<",\"due\":"<<quote(r.expectedReturnDate)
         <<",\"back\":"<<quote(r.actualReturnDate)<<",\"cond\":"<<int(r.returnCondition)<<",\"note\":"<<quote(r.returnRemark)<<"}";
        sep=",";
    }
    return o.str()+"]}";
}
}

// 仅供本机单线程服务调用。返回的字符串在下一次调用前有效。
extern "C" __declspec(dllexport) const char* lab_call(const char* cmd,const char* a,const char* b,const char* c,const char* d,const char* e,const char* f){
    try{
        string op(cmd);
        if(op=="load"){directory=a;check(data.loadAll(directory));}
        else if(op=="borrow"){check(service.borrowDevice({a,b,c,d,e}));dirty=true;}
        else if(op=="return"){
            if(string(c)!="1"&&string(c)!="2"&&string(c)!="3")throw std::runtime_error("无效归还情况");
            check(service.returnDevice({a,b,static_cast<ReturnCondition>(*c-'0'),d}));dirty=true;
        }else if(op=="devices"||op=="records"){
            check(op=="devices"?service.exportDevicesCsv(a,b):service.exportRecordsCsv(a,b));
            return "{}";
        }else if(op=="project_add"||op=="project_update"){
            const Project item{a,b,c,d};
            if(op=="project_add") check(data.addProject(item));
            else check(data.updateProject(item));
            dirty=true;
        }else if(op=="person_add"||op=="person_update"){
            const Person item{a,b,c,d,e};
            if(op=="person_add") check(data.addPerson(item));
            else check(data.updatePerson(item));
            dirty=true;
        }else if(op=="device_add"||op=="device_update"){
            Device item;
            item.deviceId=a; item.name=b; item.model=c; item.ownerProjectId=d;
            item.purchaseDate=e; item.location=f;
            item.status=DeviceStatus::Available;
            if(op=="device_add") check(data.addDevice(item));
            else check(data.updateDevice(item));
            dirty=true;
        }else if(op!="read"&&op!="save")throw std::runtime_error("未知操作");
        if(dirty && op!="read")dirty=!data.saveAll(directory).ok();
        output=snapshot();
    }catch(const std::exception& ex){output="{\"error\":"+quote(ex.what())+"}";}
    catch(...){output="{\"error\":\"数据服务异常\"}";}
    return output.c_str();
}

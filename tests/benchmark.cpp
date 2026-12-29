#include "restore.hpp"
#include "metrics.hpp"
#include <opencv2/imgproc.hpp>
#include <opencv2/imgcodecs.hpp>
#include <iostream>
#include <iomanip>
using namespace cv;
using namespace whu;

Mat degrade(const Mat& src, int seed) {
    auto kernel=psf();
    Mat tmp, output,noise(src.size(), CV_32FC3);
    copyMakeBorder(src,tmp,3,3,10,10,BORDER_WRAP);
    filter2D(tmp,output,CV_32F,kernel);
    RNG(seed).fill(noise,RNG::NORMAL,Scalar::all(0),Scalar::all(.005*255));
    output=output(Rect(10,3,src.cols,src.rows))+noise;
    output.convertTo(output,CV_8U);
    return output;
}
int main(int argc,char**argv) {
    cv::setNumThreads(1);
    Mat src=imread("data/whu_sub2_degradation.tif"),ref;
    auto val=[&](int i,float d){return argc>i?float(std::stod(argv[i])):d;};
    int mode=val(1,0);
    if(mode==0){ resize(src,ref,Size(480,384),0,0,INTER_AREA);rotate(ref,ref,ROTATE_90_CLOCKWISE); }
    if(mode==1){ resize(src,ref,Size(400,320),0,0,INTER_AREA); }
    if(mode==2){ resize(src,ref,Size(512,400),0,0,INTER_AREA);Mat tmp;GaussianBlur(ref,tmp,Size(5,5),1.1);addWeighted(ref,1.7,tmp,-.7,0,ref); }
    if(mode>=3){
        resize(src,ref,Size(400,320),0,0,INTER_AREA);
        if(mode==3||mode==5) rotate(ref,ref,ROTATE_90_CLOCKWISE);
        GaussianBlur(ref,ref,Size(5,5),.52);
        const double level=(mode==5?.24:.53);
        ref.convertTo(ref,CV_8U,level,mode==5?0:22);
    }
    auto y=degrade(ref,2026+mode);
    auto score=[&](const char* name,const Mat& result){
        auto s=evaluate(ref.data,result.data,ref.cols,ref.rows);
        std::cout<<name<<","<<std::fixed<<std::setprecision(6)<<s.ssim<<","<<s.psnr<<std::endl;
    };
    Params p;
    p.iterations=val(2,12);p.regularity=val(3,1);p.beta=val(4,.0015);p.threshold=val(5,2);
    p.smooth=val(6,.2);p.gain=val(7,0);p.radius=val(8,.8);p.power=val(9,1);
    if(argc==1) {
        score("input",y);
        Params base; base.iterations=0;
        score("binary",restore(y,base,true,true));
        score("rgb",restore(y,base,false,true));
        score("wiener",restore(y,base));
    }
    score("restore",restore(y,p));
}

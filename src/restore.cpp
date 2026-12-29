#include "restore.hpp"
#include <fftw3.h>
#include <opencv2/imgproc.hpp>
#include <cmath>
#include <stdexcept>
using namespace cv;

namespace whu {
// 对边缘像素内的圆盘覆盖面积积分。横向盒核和散焦核卷积后为 7×21。
Mat1f psf(bool binary) {
    Mat1f kernel(7, 21, 0.f);
    constexpr int n = 128;
    for (int y=-3;y<=3;++y) for(int x=-3;x<=3;++x) {
        int hits=0;
        for(int j=0;j<n;++j) for(int i=0;i<n;++i) {
            const double u=x+(i+.5)/n-.5, v=y+(j+.5)/n-.5;
            hits += binary ? (x*x+y*y<=9) : (u*u+v*v<=9);
        }
        for(int k=0;k<15;++k) kernel(y+3,x+3+k)+=hits;
    }
    kernel /= sum(kernel)[0];
    return kernel;
}
namespace {
// 实数 FFT 只保存非冗余的半个频谱。原尺寸变换使边界与退化过程一致。
struct Fourier {
    Mat1f space;
    Mat_<Vec2f> freq;
    fftwf_plan forward,backward;
    Fourier(Size s):space(s),freq(s.height,s.width/2+1){
        auto* f=reinterpret_cast<fftwf_complex*>(freq.data);
        forward=fftwf_plan_dft_r2c_2d(s.height,s.width,space[0],f,FFTW_ESTIMATE);
        backward=fftwf_plan_dft_c2r_2d(s.height,s.width,f,space[0],FFTW_ESTIMATE);
        if(!forward||!backward) throw std::runtime_error("FFTW plan failed");
    }
    ~Fourier(){fftwf_destroy_plan(forward);fftwf_destroy_plan(backward);}
    void transform(const Mat1f& x) { x.copyTo(space); fftwf_execute(forward); }
    void inverse(Mat1f& x) { fftwf_execute(backward); space.convertTo(x,CV_32F,1.0/space.total()); }
};

struct Model {
    Fourier fft;
    Mat1f h,prior,lap;
    Model(Size s, bool binary):fft(s),h(fft.freq.size()),prior(h.size()),lap(h.size()){
        auto kernel=psf(binary);
        Mat1f impulse(s,0.f);
        for(int y=0;y<kernel.rows;++y)for(int x=0;x<kernel.cols;++x)
            impulse((s.height+y-3)%s.height,(s.width+x-10)%s.width)=kernel(y,x);
        fft.transform(impulse);
        for (int y=0;y<h.rows;++y)for(int x=0;x<h.cols;++x){
            h(y,x)=fft.freq(y,x)[0];
            double u=double(x)/s.width, v=double(std::min(y,s.height-y))/s.height;
            double f=std::hypot(u,v);
            lap(y,x)=4-2*cos(2*CV_PI*u)-2*cos(2*CV_PI*v);
            prior(y,x)=.00012*pow(f/.1,2.7)*(1+pow(f/.225,6));
        }
    }
    Mat1f solve(const Mat1f& input, const Params& p,float scale) {
        fft.transform(input);
        auto data=fft.freq.clone();
        Mat1f out,inv(h.size());
        float b=p.beta*scale;
        for(size_t i=0;i<h.total();++i){
            float k=h[0][i], a=k*k, q=p.regularity*scale*prior[0][i];
            data[0][i]*=k;
            fft.freq[0][i]=data[0][i]*(1.f/(a+q));
            inv[0][i]=1.f/(a+q*p.smooth+b*lap[0][i]);
        }
        fft.inverse(out);
        int w=out.cols, r=out.rows;
        Mat1f ux(out.size(),0.f),uy(out.size(),0.f), dx(out.size()),dy(out.size()),div(out.size()),energy(out.size());
        const float tau=p.threshold*sqrtf(p.regularity/scale);
        for(int it=0;it<p.iterations;++it){
            for(int y=0;y<r;++y)for(int x=0;x<w;++x){
                float gx=out(y,x+1<w?x+1:0)-out(y,x)+ux(y,x);
                float gy=out(y+1<r?y+1:0,x)-out(y,x)+uy(y,x);
                dx(y,x)=gx;dy(y,x)=gy;energy(y,x)=gx*gx+gy*gy;
            }
            if(p.radius>0) GaussianBlur(energy,energy,Size(5,5),p.radius);
            for(size_t i=0;i<out.total();++i){
                float weight=std::min(1.f,tau/sqrtf(energy[0][i]+.0001f));
                if(p.power!=1)weight=powf(weight,p.power);
                ux[0][i]=weight*dx[0][i];uy[0][i]=weight*dy[0][i];
                dx[0][i]-=2*ux[0][i];dy[0][i]-=2*uy[0][i];
            }
            for(int y=0;y<r;++y)for(int x=0;x<w;++x)
                div(y,x)=dx(y,x?x-1:w-1)+dy(y?y-1:r-1,x)-dx(y,x)-dy(y,x);
            fft.transform(div);
            for(size_t i=0;i<h.total();++i)
                fft.freq[0][i]=(data[0][i]+b*fft.freq[0][i])*inv[0][i];
            fft.inverse(out);
        }
        if(p.gain){
            Mat1f low;
            GaussianBlur(out,low,Size(11,11),1.5);
            out+=(out-low)*p.gain;
        }
        return out;
    }
};
}
Mat restore(const Mat& input,Params p,bool binary,bool rgb){
    CV_Assert(input.type()==CV_8UC3 && input.cols>=21 && input.rows>=7);
    Mat src;
    input.convertTo(src,CV_32F);
    Matx33f m(1.f/3,1.f/3,1.f/3,1/sqrtf(6),0,-1/sqrtf(6),-1/sqrtf(18),2/sqrtf(18),-1/sqrtf(18));
    if(!rgb)transform(src,src,m);
    Mat planes[3];split(src,planes);
    Model model(input.size(),binary);
    const float scales[3]={1,65,145};
    for(int i=0;i<3;++i)
        planes[i]=model.solve(planes[i],p,rgb?3:scales[i]);
    merge(planes,3,src);
    if(!rgb)transform(src,src,m.inv());
    src.convertTo(src,CV_8U);
    return src;
}
}

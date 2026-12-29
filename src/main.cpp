#include "restore.hpp"
#include <opencv2/imgcodecs.hpp>
#include <iostream>
#include <filesystem>
int main(int argc,char** argv) try {
    if(argc<3)throw std::runtime_error("usage: restore input.tif output.tif");
    namespace fs=std::filesystem;
    if(fs::exists(argv[2]) && fs::equivalent(argv[1],argv[2]))throw std::runtime_error("cannot overwrite input");
    auto input=cv::imread(argv[1],cv::IMREAD_UNCHANGED);
    if(input.type()!=CV_8UC3||input.empty())throw std::runtime_error("expected an 8-bit RGB image");
    auto output=whu::restore(input);
    if(!cv::imwrite(argv[2],output,{cv::IMWRITE_TIFF_COMPRESSION,32773}))
        throw std::runtime_error("image write failed");
    auto check=cv::imread(argv[2],cv::IMREAD_UNCHANGED);
    if(check.size()!=input.size()||check.type()!=input.type()||cv::norm(check,output,cv::NORM_INF))
        throw std::runtime_error("lossless round trip failed");
    std::cout<<check.size()<<" RGB8 verified\n";
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n';return 1; }
